#include "project/manifest.h"
#include <QSet>
#include <sstream>
namespace rustaaja {
namespace {
QByteArray format(const toml::node &value) {
    std::ostringstream stream;
    stream << toml::toml_formatter{value};
    return QByteArray::fromStdString(stream.str());
}
struct Section {
    QString path, header;
    const toml::table *table;
};
QList<Section> sections(const toml::table &root) {
    QList<Section> out;
    auto append = [&](const toml::table &table, QString base, QString header) {
        auto path = base + "/" + QString::fromStdString(table["directory"].value_or(std::string{}));
        out.append({path, header, &table});
        return path;
    };
    if (auto parts = root["parts"].as_array())
        for (auto &part : *parts) {
            auto path = append(*part.as_table(), "manuscript", "parts");
            if (auto chapters = part.as_table()->get_as<toml::array>("chapters"))
                for (auto &ch : *chapters)
                    append(*ch.as_table(), path, "parts.chapters");
        }
    if (auto back = root["backmatter"].as_array())
        for (auto &ch : *back)
            append(*ch.as_table(), "backmatter", "backmatter");
    return out;
}
bool separate(const toml::key &key, const toml::node &value) {
    return key == "chapters" && value.is_array() && !value.as_array()->empty();
}
// toml++ positions are one-based Unicode scalar columns. Keep byte slices
// for untouched values and comments, including mixed UTF-8 and CRLF.
struct Layout {
    QByteArray bytes, nl;
    QList<int> lines{0};
    QMap<int, int> strings;
    Layout(QByteArray data, const toml::table &tree)
        : bytes(data), nl(data.contains("\r\n") ? "\r\n" : "\n") {
        for (int i = 0; i < bytes.size(); ++i)
            if (bytes[i] == '\n')
                lines << i + 1;
        mark(tree);
    }
    int at(toml::source_position pos) const {
        int i = lines.at(pos.line - 1);
        for (unsigned n = 1; n < pos.column && i < bytes.size(); ++n) {
            do {
                ++i;
            } while (i < bytes.size() && (bytes[i] & 0xc0) == 0x80);
        }
        return i;
    }
    void mark(const toml::node &node) {
        if (node.is_string())
            strings[at(node.source().begin)] = at(node.source().end);
        if (auto t = node.as_table())
            for (auto &[key, v] : *t)
                mark(v);
        if (auto a = node.as_array())
            for (auto &v : *a)
                mark(v);
    }
    QByteArray comments(int start, int end) const {
        QByteArray result;
        for (int i = start; i < end;) {
            auto match = strings.constFind(i);
            if (match != strings.cend()) {
                i = match.value();
                continue;
            }
            if (bytes[i] != '#') {
                ++i;
                continue;
            }
            auto stop = bytes.indexOf('\n', i);
            if (stop < 0 || stop >= end) {
                result += bytes.mid(i, end - i) + nl;
                break;
            }
            result += bytes.mid(i, stop - i + 1);
            i = stop + 1;
        }
        return result;
    }
    QByteArray patch(const Section &old, const Section &next, int begin, int end) const {
        struct Replacement {
            int start, end;
            QByteArray text;
        };
        QList<Replacement> edits;
        if (old.header != next.header)
            edits.append({at(old.table->source().begin), at(old.table->source().end),
                          "[[" + next.header.toUtf8() + "]]"});
        for (auto &[key, value] : *old.table) {
            if (separate(key, value))
                continue;
            auto current = next.table->get(key.str());
            int start = at(value.source().begin), stop = at(value.source().end);
            if (!current || separate(key, *current)) {
                edits.append({at(key.source().begin), stop, comments(start, stop)});
            } else if (!value.visit([&](const auto &v) {
                           auto other = current->as<std::decay_t<decltype(v)>>();
                           return other && *other == v;
                       })) {
                auto text = format(*current);
                auto notes = comments(start, stop);
                if (!notes.isEmpty())
                    text += nl + notes;
                edits.append({start, stop, text});
            }
        }
        auto result = bytes.mid(begin, end - begin);
        std::sort(edits.begin(), edits.end(), [](auto &a, auto &b) { return a.start > b.start; });
        for (auto &r : edits)
            result.replace(r.start - begin, r.end - r.start, r.text);
        for (auto &[key, v] : *next.table) {
            if (separate(key, v))
                continue;
            auto prev = old.table->get(key.str());
            if (!prev || separate(key, *prev)) {
                if (!result.endsWith('\n'))
                    result += nl;
                result +=
                    QByteArray::fromStdString(std::string(key.str())) + " = " + format(v) + nl;
            }
        }
        return result;
    }
};
} // namespace
QByteArray renderManifest(const QByteArray &source, const toml::table &original,
                          const toml::table &updated, const QMap<QString, QString> &moves) {
    if (original == updated)
        return source;
    Layout layout(source, original);
    auto old = sections(original);
    auto next = sections(updated);
    auto first = [&](const Section &s) { return layout.at(s.table->source().begin); };
    std::sort(old.begin(), old.end(),
              [&](const auto &a, const auto &b) { return first(a) < first(b); });
    QByteArray result = old.isEmpty() ? QByteArray{} : source.left(first(old.front()));
    QMap<QString, int> lookup;
    QSet<int> retained;
    bool standard = !old.empty();
    for (int i = 0; i < old.size(); ++i) {
        auto &s = old[i];
        if (s.table->is_inline() || !source.mid(first(s), 2).startsWith("[["))
            standard = false;
        if (!mapped(s.path, moves).isEmpty())
            lookup[mapped(s.path, moves)] = i;
    }
    auto end = [&](int i) -> int { return i + 1 < old.size() ? first(old[i + 1]) : source.size(); };
    if (standard) {
        if (updated["parts"].as_array()->empty())
            result += "parts = []" + layout.nl;
        for (auto &s : next) {
            if (!result.isEmpty() && !result.endsWith('\n'))
                result += layout.nl;
            if (lookup.contains(s.path)) {
                int i = lookup.value(s.path);
                retained.insert(i);
                result += layout.patch(old[i], s, first(old[i]), end(i));
            } else {
                result += "[[" + s.header.toUtf8() + "]]" + layout.nl;
                for (auto &[key, v] : *s.table)
                    if (!separate(key, v))
                        result += QByteArray::fromStdString(std::string(key.str())) + " = " +
                                  format(v) + layout.nl;
                result += layout.nl;
            }
        }
        for (int i = 0; i < old.size(); ++i)
            if (!retained.contains(i)) {
                if (!result.endsWith('\n'))
                    result += layout.nl;
                result += layout.comments(first(old[i]), end(i));
            }
        try {
            if (toml::parse(result.toStdString()) == updated)
                return result;
        } catch (const toml::parse_error &) {
        }
    }
    // Inline arrays and mixed table forms cannot always be spliced. Keep
    // their comments and require exact typed equality after formatting.
    auto formatted = format(updated);
    if (layout.nl.size() == 2)
        formatted.replace("\n", "\r\n");
    result = layout.comments(0, source.size()) + formatted + layout.nl;
    if (toml::parse(result.toStdString()) != updated)
        throw QString("Manifest round trip failed.");
    return result;
}
} // namespace rustaaja
