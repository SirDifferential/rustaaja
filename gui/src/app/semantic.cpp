#include "app/rawedit.h"
#include "spelling/live.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QInputDialog>
#include <QInputMethodEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QPaintEvent>
#include <QPainter>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTextBlock>
#include <algorithm>

namespace rustaaja {
static constexpr int objectType = QTextFormat::UserObject + 1;
static constexpr auto mime = "application/x-rustaaja-semantic+json";
QSizeF Marker::intrinsicSize(QTextDocument *doc, int, const QTextFormat &f) {
    QFontMetricsF m(doc->defaultFont());
    return {m.horizontalAdvance(f.stringProperty(QTextFormat::UserProperty)) + 24, m.height() + 10};
}
void Marker::drawObject(QPainter *p, const QRectF &rect, QTextDocument *doc, int,
                        const QTextFormat &f) {
    p->save();
    p->setFont(doc->defaultFont());
    p->setPen(QColor("#91dbd6"));
    p->setBrush(QColor("#103c43"));
    p->drawRoundedRect(rect.adjusted(1, 1, -1, -1), 5, 5);
    p->drawText(rect, Qt::AlignCenter, f.stringProperty(QTextFormat::UserProperty));
    p->restore();
}

void RawEdit::select(int from, int to) {
    QTextCursor c(document());
    c.setPosition(from);
    c.setPosition(to, QTextCursor::KeepAnchor);
    setTextCursor(c);
}
QColor EditorHighlight::base(const QString &tag, bool light) const {
    if (color.isValid())
        return color;
    if (light) {
        if (tag == "epigraph")
            return QColor("#dce6f3");
        if (tag == "verse")
            return QColor("#e6def0");
        if (tag == "strong")
            return QColor("#f4dcc0");
        static const QList<QColor> colors = {"#cee8df", "#efd9ea", "#d4e6f4", "#efe4c8", "#dce9d5"};
        return colors[qHash(tag, 0) % colors.size()];
    }
    if (tag == "epigraph")
        return QColor("#253044");
    if (tag == "verse")
        return QColor("#28203d");
    if (tag == "strong")
        return QColor("#624127");
    static const QList<QColor> colors = {"#174639", "#493250", "#23465b", "#53442b", "#284333"};
    return colors[qHash(tag, 0) % colors.size()];
}
// Composite once against the page so overlapping paragraph and character
// backgrounds never apply the same opacity twice.
QColor EditorHighlight::background(const QString &tag, QColor page) const {
    const auto ink = base(tag, page.lightness() >= 128);
    auto blend = [this](int foreground, int background) {
        return (foreground * opacity + background * (100 - opacity) + 50) / 100;
    };
    return QColor(blend(ink.red(), page.red()), blend(ink.green(), page.green()),
                  blend(ink.blue(), page.blue()));
}
// Trim the highlight, leaving Qt's line metrics and glyphs untouched.
static constexpr qreal highlightHeight = 0.90;
static QBrush highlightBrush(QColor color) {
    QLinearGradient fill(0, 0, 0, 1);
    fill.setCoordinateMode(QGradient::ObjectBoundingMode);
    fill.setColorAt(highlightHeight, color);
    fill.setColorAt(highlightHeight + 0.001, Qt::transparent);
    QBrush brush(fill);
    brush.setColor(color); // Keep the style color available to format inspectors.
    return brush;
}
void RawEdit::paintEvent(QPaintEvent *event) {
    // A block brush spans the whole wrapped paragraph. Inset its bottom by
    // a fraction of the last line only, before Qt paints text and selections.
    if (formatted) {
        QPainter painter(viewport());
        auto layout = document()->documentLayout();
        const QPoint offset(horizontalScrollBar()->value(), verticalScrollBar()->value());
        auto block = cursorForPosition(event->rect().topLeft()).block();
        for (; block.isValid(); block = block.next()) {
            auto rect = layout->blockBoundingRect(block).translated(-offset);
            if (rect.top() > event->rect().bottom())
                break;
            auto i = block.position();
            if (i >= map.cells.size() || map.cells[i].blocks.empty())
                continue;
            const auto lines = block.layout();
            if (!lines->lineCount())
                continue;
            const auto last = lines->lineAt(lines->lineCount() - 1);
            rect.setBottom(rect.top() + last.y() + last.height() * highlightHeight);
            const auto &tag = map.cells[i].blocks.last();
            painter.fillRect(rect, colors.value(tag).background(tag, page));
        }
    }
    QTextEdit::paintEvent(event);
}
static QTextCharFormat cellFormat(const Cell &cell, const QMap<QString, EditorHighlight> &colors,
                                  QColor page) {
    const bool light = page.lightness() >= 128;
    QTextCharFormat f;
    auto stack = cell.blocks + cell.tags;
    if (!stack.isEmpty()) {
        const auto background = colors.value(stack.last()).background(stack.last(), page);
        f.setBackground(highlightBrush(background));
        if (colors.contains(stack.last())) {
            const bool darkColor = qGray(background.rgb()) < 128;
            if (darkColor == light)
                f.setForeground(darkColor ? QColor("#faf7ef") : QColor("#252c30"));
        }
        f.setToolTip(stack.join(" › "));
        if (stack.size() > 1) {
            f.setUnderlineStyle(QTextCharFormat::SingleUnderline);
            const auto &outer = stack[stack.size() - 2];
            auto underline = colors.value(outer).base(outer, light);
            f.setUnderlineColor(light ? underline.darker(180) : underline.lighter(260));
        }
    }
    if (!cell.marker.isEmpty()) {
        f.setObjectType(objectType);
        f.setProperty(QTextFormat::UserProperty, cell.marker);
    }
    return f;
}
void RawEdit::decorate(int from, int to) {
    QTextCursor c(document());
    for (int i = from; i < to;) {
        auto &a = map.cells[i];
        int j = i + 1;
        while (j < to && map.cells[j].tags == a.tags && map.cells[j].blocks == a.blocks &&
               map.cells[j].marker == a.marker)
            ++j;
        if (!a.tags.isEmpty() || !a.blocks.isEmpty() || !a.marker.isEmpty()) {
            c.setPosition(i);
            c.setPosition(j, QTextCursor::KeepAnchor);
            c.setCharFormat(cellFormat(a, colors, page));
        }
        i = j;
    }
}

bool RawEdit::refuse(QString why) {
    emit refused(why);
    return false;
}
bool RawEdit::mode(bool useFormatted) {
    if (!revealMode(useFormatted))
        return false;
    preferFormatted = useFormatted;
    temporaryModePath.clear();
    return true;
}
bool RawEdit::revealMode(bool useFormatted) {
    auto b = buffer();
    if (!b || !b->manuscript)
        return refuse("Only registered prose supports formatted mode.");
    remember();
    temporaryModePath = useFormatted == preferFormatted ? QString{} : path;
    render(useFormatted);
    setFocus();
    return formatted == useFormatted;
}
void RawEdit::indentParagraph(const QTextBlock &block) {
    const auto start = block.position();
    bool indent = true;
    if (start < map.cells.size()) {
        const auto &first = map.cells[start];
        if (!first.blocks.isEmpty())
            indent = colors.value(first.blocks.last()).indent.value_or(false);
        else if (!first.tags.isEmpty())
            indent = colors.value(first.tags.last()).indent.value_or(true);
    }
    auto format = block.blockFormat();
    const auto distance = indent ? tabStopDistance() : 0;
    if (format.textIndent() != distance) {
        format.setTextIndent(distance);
        QTextCursor(block).setBlockFormat(format);
    }
}
void RawEdit::showProjection(int anchor, int pos) {
    QScopedValueRollback guard(replacing, true);
    int y = verticalScrollBar()->value();
    document()->setLayoutEnabled(false);
    setDisplayText(map.text);
    QTextCursor all(document());
    all.select(QTextCursor::Document);
    all.setCharFormat(QTextCharFormat());
    for (auto block = document()->begin(); block.isValid(); block = block.next())
        indentParagraph(block);
    decorate(0, map.text.size());
    document()->setLayoutEnabled(true);
    auto safe = [&](int at) {
        at = qBound(0, at, int(map.text.size()));
        while (at > 0 && !map.boundary(at))
            --at;
        return at;
    };
    select(safe(anchor), safe(pos));
    verticalScrollBar()->setValue(y);
    spelling->reset();
}
int RawEdit::lineCount() const {
    return formatted ? map.sourceNewlines.size() + 1 : document()->blockCount();
}
int RawEdit::sourceLine() const {
    if (!formatted)
        return textCursor().blockNumber() + 1;
    const auto &lines = map.sourceNewlines;
    const int offset = map.offset(textCursor().position());
    return 1 + (std::lower_bound(lines.begin(), lines.end(), offset) - lines.begin());
}
int RawEdit::selectedWords() const {
    auto c = textCursor();
    auto b = buffer();
    if (!b || !b->manuscript)
        return words(c.selectedText());
    if (formatted)
        return words(map.prose(c.selectionStart(), c.selectionEnd()));
    Projection raw;
    if (!raw.parse(b->bytes, b->registry))
        return -1;
    return words(raw.prose(raw.position(b->offset(c.selectionStart())),
                           raw.position(b->offset(c.selectionEnd()))));
}
bool RawEdit::safeSelection(int a, int b) {
    if (!formatted || isReadOnly() || !buffer() || generation != buffer()->revision)
        return refuse("Choose an editable formatted scene.");
    if (a > b || !map.boundary(a) || !map.boundary(b))
        return refuse("Select a complete character or escape.");
    return true;
}
bool RawEdit::commit(int at, int end, const QByteArray &bytes, int cursor, const QString &expected,
                     bool group) {
    auto buf = buffer();
    if (!buf || generation != buf->revision || at < 0 || end < at || end > buf->bytes.size())
        return refuse("Stale source range.");
    auto candidate = buf->bytes;
    candidate.replace(at, end - at, bytes);
    Projection next;
    if (!next.parse(candidate, buf->registry))
        return refuse(next.error + " · Edit the boundary in raw mode.");
    if (next.text != expected)
        return refuse("This would change other visible text. Use raw mode.");
    if (!store->splice(path, generation, at, end, bytes, group))
        return refuse("Source changed or too large.");
    generation = buf->revision;
    map = std::move(next);
    buf->current = words(map.prose());
    pending.clear();
    continuation.clear();
    showProjection(cursor, cursor);
    ensureCursorVisible();
    emit edited();
    return true;
}
bool RawEdit::replace(QString value, bool typing) {
    auto buf = buffer();
    if (!buf || !formatted)
        return false;
    value.replace("\r\n", "\n");
    if (!value.isValidUtf16())
        return refuse("Invalid Unicode input.");
    QByteArray bytes = escapeProse(value);
    if (buf->crlf)
        bytes.replace("\n", "\r\n");
    Projection insert;
    if (!insert.parse(bytes, buf->registry))
        return refuse(insert.error);
    const bool applied = edit(insert, bytes, typing);
    if (applied && typing)
        spelling->typed();
    return applied;
}

bool RawEdit::edit(const Projection &insert, const QByteArray &bytes, bool typing) {
    auto a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    if (!safeSelection(a, b))
        return false;
    auto buf = buffer();
    int cursor = a + insert.text.size();
    int pos = map.offset(a);
    if (a == map.text.size() && map.text.endsWith('\n'))
        pos = buf->bytes.size();
    auto inherited = map.affinity(a);
    if (typing && a == b && a > 0 && !continuation.isEmpty() && pending.isEmpty() &&
        map.cells[a - 1].tags.contains(continuation) && !bytes.contains('\n')) {
        pos = map.cells[a - 1].hi;
        inherited = map.cells[a - 1].tags;
    }
    // Ordinary literal typing cannot introduce a delimiter. Shift only
    // affected intervals, preserving the widget's existing layout.

    if (a == b && typing && pending.isEmpty() && !bytes.isEmpty() && !bytes.contains('\n') &&
        (a == 0 || map.cells[a - 1].marker.isEmpty()) &&
        (a == map.cells.size() || map.cells[a].marker.isEmpty()) &&
        (a < map.cells.size() || map.spans.empty())) {
        auto extra = insert.cells;
        for (auto &c : extra) {
            c.lo += pos;
            c.hi += pos;
            c.tags = inherited;
            if (a < map.cells.size())
                c.blocks = map.cells[a].blocks;
        }
        if (!store->splice(path, generation, pos, pos, bytes, true))
            return refuse("Source changed or too large.");
        generation = buf->revision;
        for (int j = a; j < map.cells.size(); ++j) {
            map.cells[j].lo += bytes.size();
            map.cells[j].hi += bytes.size();
        }
        for (auto &span : map.spans) {
            if (pos <= span.start) {
                span.start += bytes.size();
                span.first += insert.text.size();
            }
            if (pos < span.stop) {
                span.stop += bytes.size();
                span.last += insert.text.size();
            }
        }
        map.text.insert(a, insert.text);
        for (int j = 0; j < extra.size(); ++j)
            map.cells.insert(a + j, extra[j]);
        QScopedValueRollback guard(replacing, true);
        auto c = textCursor();
        c.insertText(insert.text, cellFormat(extra.first(), colors, page));
        if (a == c.block().position())
            indentParagraph(c.block());
        setTextCursor(c);
        ensureCursorVisible();
        emit edited();
        return true;
    }
    auto expected = map.text;
    expected.replace(a, b - a, insert.text);
    if (a != b && bytes.isEmpty()) {
        if (a == 0 && b == map.text.size())
            return commit(0, buf->bytes.size(), {}, 0, expected);
        for (auto &span : map.spans) {
            if (a != span.first)
                continue;
            if (b + 1 == span.last && map.text[b] == '\n')
                return commit(span.start, span.stop, {}, a, expected);
            if (b == span.last) {
                auto end = span.stop;
                if (end < buf->bytes.size())
                    end += buf->bytes[end] == '\r' ? 2 : 1;
                return commit(span.start, end, {}, a, expected);
            }
        }
    }
    if (a != b && !sameRegion(map, a, b)) {
        if (b == a + 1 && !map.cells[a].marker.isEmpty() && !bytes.isEmpty())
            return refuse("Use directive properties or delete the marker first.");
        if (a == 0 && b == map.cells.size())
            return commit(0, buf->bytes.size(), bytes, cursor, expected);
        if (b == a + 1 && !map.cells[a].marker.isEmpty() && bytes.isEmpty())
            return commit(map.cells[a].lo, map.cells[a].hi, {}, a, expected);
        return refuse("Select a single marker or prose within one block. Edit structural "
                      "boundaries in raw mode.");
    }
    auto added = bytes;
    if (!pending.isEmpty() && !bytes.isEmpty()) {
        if (insert.text.trimmed().isEmpty())
            return refuse("Type a non-space character to start a style.");
        auto tag = pending.toUtf8();
        if (!inherited.contains(pending))
            added = "[" + tag + "]" + bytes + "[/" + tag + "]";
        else
            added = "[/" + tag + "]" + bytes + "[" + tag + "]";
    }
    if (a == b) {
        if (!inherited.isEmpty() && insert.text == "\n" && a > 0 && map.text[a - 1] == '\n') {
            int first = leftEdge(map, a), last = rightEdge(map, a);
            auto split = map.fragment(buf->bytes, first, a - 1) +
                         buf->bytes.mid(map.cells[a - 1].lo, pos - map.cells[a - 1].lo) + added +
                         map.fragment(buf->bytes, a, last);
            return commit(startByte(map, first), endByte(map, last), split, cursor, expected);
        }
        auto style = pending;
        bool begin = typing && !style.isEmpty() && !inherited.contains(style);
        bool applied = commit(pos, pos, added, cursor, expected, begin);
        if (applied && begin) {
            continuation = style;
            store->continueTyping(map.cells[cursor - 1].hi);
        }
        return applied;
    }
    int first = leftEdge(map, a), last = rightEdge(map, b);
    auto replacement =
        map.fragment(buf->bytes, first, a) + added + map.fragment(buf->bytes, b, last);
    if (!added.isEmpty() && !inherited.isEmpty() && inherited == map.affinity(b) &&
        std::all_of(map.cells.cbegin() + a, map.cells.cbegin() + b,
                    [&](auto &c) { return c.tags == inherited; }))
        return commit(pos, map.offset(b), added, cursor, expected);
    return commit(startByte(map, first), endByte(map, last), replacement, cursor, expected);
}
bool RawEdit::toggle(const QString &tag) {
    auto buf = buffer();
    if (!buf)
        return false;
    if (formatted && buf->registry.blocks.contains(tag))
        return blockStyle(tag);
    if (!formatted || !buf->registry.inlines.contains(tag))
        return refuse("Choose an inline style in formatted mode.");
    int a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    if (!safeSelection(a, b))
        return false;
    if (a == b) {
        store->separate();
        if (tag == continuation) {
            continuation.clear();
            return true;
        }
        continuation.clear();
        pending = pending == tag ? QString() : tag;
        return true;
    }
    if (map.text.mid(a, b - a).trimmed().isEmpty() ||
        map.text.mid(a, b - a).contains(QChar::ObjectReplacementCharacter))
        return refuse("Select prose without image or page break markers.");
    bool remove = true;
    for (int i = a; i < b; ++i)
        if (!map.text[i].isSpace() && !map.cells[i].tags.contains(tag))
            remove = false;
    int first = leftEdge(map, a), last = rightEdge(map, b);
    int lo = startByte(map, first), hi = endByte(map, last);
    // Capture hidden block delimiters before changing the inline stacks.
    QMap<int, QByteArray> gaps;
    for (int i = first + 1; i < last; ++i) {
        if (map.cells[i - 1].hi == map.cells[i].lo)
            continue;
        int left = endByte(map, i), right = startByte(map, i);
        if (left < right)
            gaps.insert(i, buf->bytes.mid(left, right - left));
    }
    // Edit only a temporary tag stack per selected unit. The raw slices,
    // including escaped tokens, are reused by the balanced serializer.
    QList<QStringList> before;
    int lineEnd = a;
    bool hasText = false;
    for (int i = a; i < b; ++i) {
        auto &tags = map.cells[i].tags;
        before.append(tags);
        tags.removeAll(tag);
        if (i >= lineEnd) {
            lineEnd = i;
            while (lineEnd < b && map.text[lineEnd] != '\n')
                ++lineEnd;
            hasText = !QStringView(map.text).mid(i, lineEnd - i).trimmed().isEmpty();
        }
        if (!remove && hasText)
            tags.prepend(tag);
    }
    QByteArray result;
    int start = first;
    for (auto it = gaps.cbegin(); it != gaps.cend(); ++it) {
        result += map.fragment(buf->bytes, start, it.key());
        result += it.value();
        start = it.key();
    }
    result += map.fragment(buf->bytes, start, last);
    for (int i = a; i < b; ++i)
        map.cells[i].tags = before[i - a];
    bool ok = commit(lo, hi, result, b, map.text);
    if (ok)
        select(a, b);
    return ok;
}
bool RawEdit::blockStyle(const QString &tag) {
    auto buf = buffer();
    int a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    if (!safeSelection(a, b) || map.text.isEmpty())
        return false;
    if (a == map.text.size() && a > 0 && map.text[a - 1] != '\n')
        --a;
    if (a >= map.text.size())
        return refuse("Choose a prose paragraph.");
    auto blank = [](QChar c) { return c == ' ' || c == '\t'; };
    auto emptyLine = [&](int start) {
        while (start < map.text.size() && blank(map.text[start]))
            ++start;
        return start == map.text.size() || map.text[start] == '\n';
    };
    while (a > 0 && map.text[a - 1] != '\n')
        --a;
    while (a > 0) {
        int prev = a - 1;
        while (prev > 0 && map.text[prev - 1] != '\n')
            --prev;
        if (emptyLine(prev) || !sameRegion(map, prev, a + 1))
            break;
        a = prev;
    }
    if (b > a && map.text[b - 1] == '\n')
        --b;
    while (b < map.text.size()) {
        if (map.text[b] == '\n' && (emptyLine(b + 1) || !sameRegion(map, b, b + 2)))
            break;
        ++b;
    }
    if (a >= b || !sameRegion(map, a, b) || map.text.mid(a, b - a).trimmed().isEmpty())
        return refuse("Choose a prose paragraph.");
    int lo = startByte(map, a), hi = endByte(map, b);
    QByteArray nl = buf->crlf ? "\r\n" : "\n";

    auto open = "[" + tag.toUtf8() + "]" + nl, close = nl + "[/" + tag.toUtf8() + "]";
    auto body = buf->bytes.mid(lo, hi - lo);
    if (map.cells[a].blocks.contains(tag)) {
        for (auto &span : map.spans) {
            if (span.name != tag || span.first > a || span.last < b)
                continue;
            if (map.cells[a].blocks.last() != tag)
                return refuse("Remove inner block styles first.");
            auto prefix = buf->bytes.mid(span.start, lo - span.start);
            auto suffix = buf->bytes.mid(hi, span.stop - hi);
            if (a == span.first)
                prefix.clear();
            else
                prefix += close.mid(nl.size()) + nl;
            if (b == span.last || (b + 1 == span.last && map.text[b] == '\n'))
                suffix.clear();
            else
                suffix = nl + open.left(open.size() - nl.size()) + suffix;
            return commit(span.start, span.stop, prefix + body + suffix, b, map.text);
        }
        return refuse("Choose one styled block.");
    }
    return commit(lo, hi, open + body + close, b, map.text);
}
QMimeData *RawEdit::semanticCopy() const {
    auto data = new QMimeData;
    int a = textCursor().selectionStart(), b = textCursor().selectionEnd();
    auto buf = buffer();
    if (!buf || generation != buf->revision || !map.boundary(a) || !map.boundary(b) || a == b)
        return data;
    auto plain = map.text.mid(a, b - a);
    plain.remove(QChar::ObjectReplacementCharacter);
    data->setText(plain);
    // Keep interior tags byte-for-byte, balancing just the clipped edges.
    // The parser below must recover the exact selected display text.
    const auto &left = map.cells[a], &right = map.cells[b - 1];
    QByteArray fragment;
    for (const auto &name : left.blocks)
        fragment += "[" + name.toUtf8() + "]\n";
    for (const auto &name : left.tags)
        fragment += "[" + name.toUtf8() + "]";
    fragment.append(buf->bytes.constData() + left.lo, right.hi - left.lo);
    for (auto i = right.tags.crbegin(); i != right.tags.crend(); ++i)
        fragment += "[/" + i->toUtf8() + "]";
    for (auto i = right.blocks.crbegin(); i != right.blocks.crend(); ++i)
        fragment += "\n[/" + i->toUtf8() + "]";
    if (a == 0 && b == map.text.size())
        fragment = buf->bytes;
    Projection check;
    if (check.parse(fragment, buf->registry) && check.text == map.text.mid(a, b - a)) {
        data->setData(mime,
                      QJsonDocument(QJsonObject{{"v", 1}, {"source", QString::fromUtf8(fragment)}})
                          .toJson(QJsonDocument::Compact));
    }
    return data;
}
void RawEdit::cut() {
    if (!isReadOnly()) {
        if (formatted)
            copyVisible(true);
        else
            QTextEdit::cut();
    }
}
void RawEdit::copy() {
    if (formatted)
        copyVisible();
    else
        QTextEdit::copy();
}
void RawEdit::copyVisible(bool cut) {
    if (!textCursor().hasSelection())
        return;
    auto data = semanticCopy();
    if (!data->hasFormat(mime) && data->text().isEmpty()) {
        delete data;
        refuse("Select a complete character or directive.");
        return;
    }
    auto clipboard = QApplication::clipboard();
    clipboard->setMimeData(data);
    if (cut) {
        if (clipboard->mimeData() != data) {
            refuse("Clipboard unavailable. Selection kept.");
            return;
        }
        replace({});
    }
}
bool RawEdit::pasteData(const QMimeData &data) {
    if (!formatted || isReadOnly())
        return false;
    auto plain = data.text();
    if (data.hasFormat(mime)) {
        auto json = data.data(mime);
        auto obj = json.size() <= 16 * 1024 * 1024 && json.isValidUtf8()
                       ? QJsonDocument::fromJson(json).object()
                       : QJsonObject();
        auto source = obj.value("source").toString();
        auto bytes = source.toUtf8();
        Projection insert;
        bool valid = obj["v"] == 1 && source.isValidUtf16() && !bytes.isEmpty() &&
                     insert.parse(bytes, buffer()->registry);
        bool missing = valid && std::any_of(insert.assets.cbegin(), insert.assets.cend(),
                                            [&](auto &asset) { return !store->hasAsset(asset); });
        auto display = insert.text;
        if (valid && !missing && display.remove(QChar::ObjectReplacementCharacter) == plain)
            return edit(insert, bytes, false);
        if (plain.isEmpty())
            return refuse("Invalid fragment or missing image. Nothing pasted.");
        if (missing || insert.error.contains("Unknown")) {
            auto saved = path;
            auto revision = generation;
            auto selection = textCursor();
            if (QMessageBox::question(this, "Unavailable style or image",
                                      "Paste visible plain text instead?",
                                      QMessageBox::Yes | QMessageBox::Cancel,
                                      QMessageBox::Cancel) != QMessageBox::Yes ||
                saved != path || revision != generation ||
                selection.anchor() != textCursor().anchor() ||
                selection.position() != textCursor().position())
                return false;
        }
        emit refused("Unavailable or invalid semantic clipboard. Pasting literal plain text.");
    }
    return !plain.isEmpty() && replace(plain);
}
// Dialogue can continue across paragraphs. Choose each quote from the preceding
// visible character so missing delimiters and hidden tags cannot flip later quotes.
static QString smartQuotes(QString input, QStringView before) {
    QChar previous = before.isEmpty() ? QChar() : before.back();
    for (auto &ch : input) {
        if (ch == u'"' || ch == u'\'') {
            const QChar openMark = ch == u'"' ? u'“' : u'‘';
            const QChar closeMark = ch == u'"' ? u'”' : u'’';
            const bool opening =
                previous.isNull() || previous.isSpace() ||
                previous.category() == QChar::Punctuation_Open ||
                (previous.category() == QChar::Punctuation_InitialQuote && previous != openMark) ||
                previous == QChar::ObjectReplacementCharacter;
            ch = opening ? openMark : closeMark;
        }
        previous = ch;
    }
    return input;
}

void RawEdit::semanticKey(QKeyEvent *e) {
    if (e->matches(QKeySequence::Copy))
        return copy();
    if (isReadOnly()) {
        QTextEdit::keyPressEvent(e);
        return;
    }
    if (e->matches(QKeySequence::Cut))
        return cut();
    if (e->matches(QKeySequence::Italic) && registry().inlines.contains("emphasis")) {
        toggle("emphasis");
        return;
    }
    if (e->matches(QKeySequence::Bold) && registry().inlines.contains("strong")) {
        toggle("strong");
        return;
    }
    if (e->matches(QKeySequence::Paste))
        return paste();
    const bool ctrl = e->modifiers() & Qt::ControlModifier;
    const auto mode =
        e->modifiers() & Qt::ShiftModifier ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
    auto key = e->key();
    if (ctrl && (key == Qt::Key_Up || key == Qt::Key_Down)) {
        auto c = textCursor();
        c.movePosition(key == Qt::Key_Up ? QTextCursor::PreviousBlock : QTextCursor::NextBlock,
                       mode);
        setTextCursor(c);
        return;
    }
    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        auto c = textCursor();
        bool back = key == Qt::Key_Backspace;
        if (!c.hasSelection()) {
            auto op = ctrl ? (back ? QTextCursor::PreviousWord : QTextCursor::NextWord)
                           : (back ? QTextCursor::PreviousCharacter : QTextCursor::NextCharacter);
            if (!c.movePosition(op, QTextCursor::KeepAnchor))
                return;
            while (!map.boundary(c.position())) {
                if (!c.movePosition(back ? QTextCursor::PreviousCharacter
                                         : QTextCursor::NextCharacter,
                                    QTextCursor::KeepAnchor))
                    return;
            }
            setTextCursor(c);
        }
        replace({});
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        replace("\n");
        return;
    }
    if (!e->text().isEmpty() && (!ctrl || e->modifiers() & Qt::AltModifier) &&
        (e->text().front().unicode() >= 32 || e->text() == "\t")) {
        replace(smartQuotes(e->text(), QStringView(map.text).left(textCursor().selectionStart())),
                true);
        return;
    }
    if (e->matches(QKeySequence::SelectAll) || key == Qt::Key_Left || key == Qt::Key_Right ||
        key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp ||
        key == Qt::Key_PageDown || key == Qt::Key_Home || key == Qt::Key_End) {
        pending.clear();
        continuation.clear();
        QTextEdit::keyPressEvent(e);
        auto c = textCursor();
        if ((key == Qt::Key_Left || key == Qt::Key_Right) && !map.boundary(c.position())) {
            while (!map.boundary(c.position()) &&
                   c.movePosition(key == Qt::Key_Left ? QTextCursor::PreviousCharacter
                                                      : QTextCursor::NextCharacter,
                                  mode)) {
            }
            setTextCursor(c);
        }
    }
}
void RawEdit::inputMethodEvent(QInputMethodEvent *e) {
    if (!formatted || isReadOnly())
        return QTextEdit::inputMethodEvent(e);
    if (!buffer())
        return;
    if (!e->commitString().isEmpty() || e->replacementLength()) {
        QInputMethodEvent clear;
        QTextEdit::inputMethodEvent(&clear);
        if (e->replacementLength() || e->replacementStart()) {
            int a = textCursor().position() + e->replacementStart(), b = a + e->replacementLength();
            if (!safeSelection(a, b))
                return;
            select(a, b);
        }
        if (!replace(smartQuotes(e->commitString(),
                                 QStringView(map.text).left(textCursor().selectionStart()))))
            return;
    }
    if (!e->preeditString().isEmpty() || e->commitString().isEmpty()) {
        if (textCursor().hasSelection() && !e->preeditString().isEmpty()) {
            refuse("Finish the selection before composing.");
            return;
        }
        QInputMethodEvent preedit(e->preeditString(), e->attributes());
        QTextEdit::inputMethodEvent(&preedit);
    }
    spelling->composition(!e->preeditString().isEmpty());
    e->accept();
}

void RawEdit::pageBreak() { insertDirective("[pagebreak /]"); }
bool RawEdit::insertDirective(QByteArray bytes) {
    if (!formatted || isReadOnly())
        return false;
    auto pos = textCursor().selectionStart();
    auto nl = buffer()->crlf ? "\r\n" : "\n";
    if (pos && map.text[pos - 1] != '\n')
        bytes.prepend(nl);
    int end = textCursor().selectionEnd();
    if (end < map.text.size() && map.text[end] != '\n')
        bytes.append(nl);
    Projection p;
    pending.clear();
    return p.parse(bytes, registry()) &&
           p.text.trimmed() == QString(QChar::ObjectReplacementCharacter) && edit(p, bytes, false);
}
void RawEdit::directiveProperties() {
    auto pos = textCursor().selectionStart();
    if (!formatted || pos >= map.cells.size() || map.cells[pos].marker.isEmpty()) {
        refuse("Select an image or page break first.");
        return;
    }
    auto cell = map.cells[pos];
    auto file = path;
    auto rev = generation;
    bool ok = false;
    auto input = QInputDialog::getMultiLineText(
        this, "Directive properties", "Single directive",
        decode(buffer()->bytes.mid(cell.lo, cell.hi - cell.lo)), &ok);
    if (!ok || file != path || rev != generation || !safeSelection(pos, pos + 1))
        return;
    Projection p;
    auto bytes = input.toUtf8();
    if (buffer()->crlf)
        bytes.replace("\n", "\r\n");
    if (!p.parse(bytes, registry()) || !p.spans.empty() ||
        p.text != QString(QChar::ObjectReplacementCharacter) ||
        (!p.assets.empty() && !store->hasAsset(p.assets.first()))) {
        refuse("Enter one valid directive with an available project image.");
        return;
    }
    commit(cell.lo, cell.hi, bytes, pos + 1, map.text);
}
} // namespace rustaaja
