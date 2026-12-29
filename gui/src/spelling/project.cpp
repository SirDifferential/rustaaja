#include "spelling/project.h"
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <sstream>
#include <toml++/toml.hpp>

namespace rustaaja {
namespace {
const QString wordPath = ".rustaaja-gui/dictionary.txt";
const QString configPath = ".rustaaja-gui/proofreading.toml";
constexpr int limit = 8388608;

QString key(QString word) {
    return word.replace(u'’', u'\'').normalized(QString::NormalizationForm_C).toCaseFolded();
}
bool validId(const QString &id) {
    return ProjectFiles::component(id) && !id.contains('\n') && !id.contains('\r');
}
} // namespace

QString learnedForm(QString word, Learn kind) {
    if (kind == Learn::Name) {
        static const QRegularExpression possessive(R"(['’][sS]?\z)");
        word.remove(possessive);
    }
    return word;
}

QString SpellingOptions::add(const QString &input, Learn kind) {
    const auto word = learnedForm(input, kind);
    static const QRegularExpression single(R"(\A\p{L}[\p{L}\p{M}]*(?:['’]\p{L}[\p{L}\p{M}]*)*\z)");
    if (word.size() > 100 || !single.match(word).hasMatch())
        return "Enter one word, using letters and internal apostrophes.";
    const auto normalized = key(word);
    if (!words.contains(normalized))
        words.insert(normalized, word);
    // Trailing apostrophes (names ending in s) are already token boundaries.
    // Tokens longer than 100 UTF-16 units are skipped by the checker.
    if (kind == Learn::Name && !normalized.endsWith('s') && word.size() <= 98)
        return add(word + "'s");
    return {};
}

DictionaryFiles SpellingOptions::resolve() const {
    if (!custom.isEmpty()) {
        auto base = custom.chopped(4);
        return {base + ".aff", base + ".dic"};
    }
    for (const auto &pair : DictionaryFiles::installed())
        if (pair.name() == id)
            return pair;
    return {};
}

ProjectDictionary::ProjectDictionary(const ProjectFiles &root) : files(root) {
    preference = "proofreading/" + QString::fromLatin1(root.path().toUtf8().toHex());
    refresh();
}

void ProjectDictionary::refresh() {
    current = SpellingOptions{.version = current.version + 1};
    config = files.read(configPath, limit);
    entries = files.read(wordPath, limit);
    configError = config.error;
    wordsError = entries.error;
    lookupError.clear();
    if (!config.missing && configError.isEmpty()) {
        try {
            auto table = toml::parse(config.bytes.toStdString());
            if (table.contains("dictionary")) {
                auto name = table["dictionary"].value<std::string>();
                if (!name || !validId(QString::fromStdString(*name)))
                    configError = "Invalid dictionary identifier.";
                else
                    current.id = QString::fromStdString(*name);
            }
        } catch (const toml::parse_error &) {
            configError = "Invalid proofreading.toml. Repair it and refresh the project.";
        }
    }
    savedPath = QSettings().value(preference).toString();
    if (QFileInfo(savedPath).isAbsolute() && savedPath.endsWith(".aff") &&
        QFileInfo(savedPath).completeBaseName() == current.id)
        current.custom = savedPath;
    if (!entries.bytes.isValidUtf8())
        wordsError = "Expected UTF-8 in dictionary.txt.";
    if (wordsError.isEmpty()) {
        for (auto line : QString::fromUtf8(entries.bytes).split('\n')) {
            if (line.endsWith('\r'))
                line.chop(1);
            if (!line.isEmpty() && !current.add(line).isEmpty()) {
                wordsError =
                    "Invalid dictionary.txt. Use one word per line and refresh the project.";
                current.words.clear();
                break;
            }
        }
    }
    emit changed(true);
}

bool SpellingOptions::accepts(const QString &word, const QSet<QString> &ignored) const {
    const auto normalized = key(word);
    return words.contains(normalized) || ignored.contains(normalized) ||
           (normalized.endsWith("'s") && ignored.contains(normalized.chopped(2)));
}
void ProjectDictionary::ignore(const QString &word) {
    ignored.insert(key(word));
    emit changed(false);
}
QString ProjectDictionary::learn(const QString &word, Learn kind) {
    auto next = current;
    auto problem = next.add(word, kind);
    return problem.isEmpty() ? save(next) : problem;
}

QString ProjectDictionary::save(SpellingOptions next) {
    if (next.version != current.version)
        return "Project spelling changed. Reopen Options.";
    const bool wordsChanged = next.words != current.words;
    const bool idChanged = next.id != current.id;
    const bool pathChanged = next.custom != current.custom || (idChanged && !savedPath.isEmpty());
    const bool select = idChanged || pathChanged;
    if (!wordsChanged && !select && !next.clearIgnored)
        return {};
    if (locked && (wordsChanged || select))
        return "This project is read-only.";
    auto readOnly = [](const Source &s) {
        return !s.missing && s.error.isEmpty() && !(s.stamp.mode & 0222);
    };
    if ((wordsChanged && readOnly(entries)) || (idChanged && readOnly(config)))
        return "The project spelling file is read-only.";
    if (wordsChanged && !wordsError.isEmpty())
        return wordsError;
    if (select) {
        if (!configError.isEmpty())
            return configError;
        if (!next.custom.isEmpty() &&
            (!QFileInfo(next.custom).isAbsolute() || !next.custom.endsWith(".aff")))
            return "Choose an absolute path to the .aff file.";
        const auto pair = next.resolve();
        if (!validId(next.id) || pair.name() != next.id)
            return "Choose an installed dictionary or browse for its .aff or .dic file.";
        Dictionary test;
        if (auto error = test.load(pair); !error.isEmpty())
            return error;
    }
    QByteArray data, settings;
    if (wordsChanged) {
        for (const auto &word : std::as_const(next.words))
            data += word.toUtf8() + '\n';
        if (data.size() > limit)
            return "The project dictionary exceeds 8 MiB.";
        if (files.read(wordPath, limit) != entries)
            return "dictionary.txt changed. Refresh the project before saving.";
    }
    if (select && files.read(configPath, limit) != config)
        return "proofreading.toml changed. Refresh the project before saving.";
    if (idChanged) {
        auto table = toml::parse(config.bytes.toStdString());
        table.insert_or_assign("dictionary", next.id.toStdString());
        std::ostringstream stream;
        stream << toml::toml_formatter(table);
        settings = QByteArray::fromStdString(stream.str()) + "\n";
        if (settings.size() > limit)
            return "The proofreading configuration exceeds 8 MiB.";
    }
    if (wordsChanged || idChanged) {
        if (auto error = files.ensureStatsDirectory(); !error.isEmpty())
            return error;
    }
    QSettings local;
    const auto previous = local.value(preference);
    if (pathChanged) {
        if (previous.toString() != savedPath)
            return "Local dictionary path changed. Refresh the project.";
        if (next.custom.isEmpty())
            local.remove(preference);
        else
            local.setValue(preference, next.custom);
        local.sync();
    }
    QString error;
    if (pathChanged && local.status() != QSettings::NoError)
        error = "Cannot save the local dictionary path.";
    const auto original = config;
    if (error.isEmpty() && idChanged)
        error = files.write(configPath, settings, config);
    if (error.isEmpty() && wordsChanged) {
        error = files.write(wordPath, data, entries);
        if (!error.isEmpty() && idChanged) {
            const auto rollback = original.missing
                                      ? files.discardCreated(configPath, config)
                                      : files.write(configPath, original.bytes, config);
            if (!rollback.isEmpty())
                error += "\nCannot restore proofreading.toml. " + rollback;
        }
    }
    if (!error.isEmpty()) {
        if (pathChanged) {
            if (previous.isValid())
                local.setValue(preference, previous);
            else
                local.remove(preference);
            local.sync();
            if (local.status() != QSettings::NoError)
                error += "\nCould not restore local preferences.";
        }
        return error;
    }
    if (pathChanged)
        savedPath = next.custom;
    if (next.clearIgnored)
        ignored.clear();
    next.clearIgnored = false;
    ++next.version;
    current = std::move(next);
    if (select)
        lookupError.clear();
    emit changed(select);
    return {};
}
} // namespace rustaaja
