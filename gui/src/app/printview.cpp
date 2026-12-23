#include "app/printview.h"
#include "app/browser.h"
#include "project/art.h"
#include <QComboBox>
#include <QFontDatabase>
#include <QLabel>
#include <QRawFont>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <toml++/toml.hpp>
namespace rustaaja {
namespace {
QByteArray content(Browser &b, QString path) {
    if (auto doc = b.documents.find(path))
        return doc->bytes;
    return b.projectFiles().read(path, 8388608).bytes;
}
QString str(const toml::table &t, std::string_view key) {
    return QString::fromStdString(t[key].value_or(std::string{}));
}
struct Context {
    QTextCharFormat text;
    QTextBlockFormat block;
};
struct Renderer {
    const ProjectFiles &files;
    const toml::table &profile;
    QStringList warnings;
    QMap<QString, QString> families;
    void warn(QString msg) {
        if (!warnings.contains(msg) && warnings.size() < 4)
            warnings << msg;
    }
    void apply(Context &c, const toml::table &s) {
        auto &f = c.text;
        auto &b = c.block;
        auto font = str(s, "font");
        if (!font.isEmpty()) {
            if (!families.contains(font)) {
                auto file = QString::fromStdString(
                    profile["fonts"][font.toStdString()]["file"].value_or(std::string{}));
                QString family;
                if (file.startsWith("assets/fonts/")) {
                    auto src = files.read(file, 16 * 1024 * 1024);
                    if (!src.bytes.isEmpty())
                        family = QRawFont(src.bytes, 16).familyName();
                }
                if (!family.isEmpty() && QFontDatabase::families().contains(family))
                    families.insert(font, family);
                else {
                    families.insert(font, {});
                    warn("Using a substitute for " + font);
                }
            }
            if (!families.value(font).isEmpty())
                f.setFontFamilies({families[font]});
        }
        auto length = [&](const char *key, double em) {
            auto v = str(s, key);
            static const QRegularExpression pattern("^([0-9]+(?:\\.[0-9]+)?)(em|pt)$");
            auto m = pattern.match(v);
            double result = m.captured(1).toDouble() * (m.captured(2) == "em" ? em : 1.);
            if (!m.hasMatch() || result > 1000) {
                warn("Invalid or oversized length");
                return 0.;
            }
            return result;
        };
        if (s.contains("font_size"))
            f.setFontPointSize(qBound(1., length("font_size", f.fontPointSize()), 160.));
        if (auto v = s["italic"].value<bool>())
            f.setFontItalic(*v);
        if (auto v = s["underline"].value<bool>())
            f.setFontUnderline(*v);
        if (auto v = s["strikethrough"].value<bool>())
            f.setFontStrikeOut(*v);
        if (s.contains("weight"))
            f.setFontWeight(str(s, "weight") == "bold" ? QFont::Bold : QFont::Normal);
        if (auto v = s["justify"].value<bool>())
            b.setAlignment(*v ? Qt::AlignJustify : Qt::AlignLeft);
        auto align = str(s, "alignment");
        if (!align.isEmpty())
            b.setAlignment(align == "center"    ? Qt::AlignHCenter
                           : align == "right"   ? Qt::AlignRight
                           : align == "justify" ? Qt::AlignJustify
                                                : Qt::AlignLeft);
        auto px = [&](const char *key) { return length(key, f.fontPointSize()) * 96 / 72; };
        if (s.contains("paragraph_indent"))
            b.setTextIndent(px("paragraph_indent"));
        if (s.contains("margin_left"))
            b.setLeftMargin(px("margin_left"));
        if (s.contains("margin_right"))
            b.setRightMargin(px("margin_right"));
        if (s.contains("spacing_before"))
            b.setTopMargin(px("spacing_before"));
        if (s.contains("spacing_after"))
            b.setBottomMargin(px("spacing_after"));
        if (s.contains("line_height"))
            b.setLineHeight(length("line_height", 1) * 100, QTextBlockFormat::ProportionalHeight);
        for (const auto key : {"baseline", "letter_spacing", "small_caps", "color", "background"})
            if (s.contains(key))
                warn("Some style properties omitted");
    }
    void style(Context &c, QString name) {
        if (auto t = profile["styles"][name.toStdString()].as_table())
            apply(c, *t);
        else
            warn("Missing style · " + name);
    }
    void image(QTextCursor &cursor, const QMap<QString, QString> &fields, int width, int pos) {
        auto path = fields["src"];
        auto overrides = profile["image_overrides"];
        auto key = path.toStdString();
        if (overrides[key]) {
            path = QString::fromStdString(overrides[key].value_or(std::string{}));
            if (overrides[path.toStdString()])
                path.clear();
        }
        bool full = fields["layout"] == "fullpage";
        auto b = cursor.blockFormat();
        b.setAlignment(Qt::AlignHCenter);
        b.setTextIndent(0);
        b.setLineHeight(100, QTextBlockFormat::ProportionalHeight);
        cursor.setBlockFormat(b);
        int target =
            qMax(1, int(width * fields.value("width", "100%").chopped(1).toDouble() / 100));
        QImage art;
        if (path.startsWith("assets/images/"))
            art = artwork(files.read(path, 64 * 1024 * 1024).bytes, target);
        if (art.isNull()) {
            warn("Missing or invalid image override or asset");
            cursor.insertText("[Image · " + fields["alt"] + "]");
            return;
        }
        QTextImageFormat fmt;
        fmt.setName("scene-art:" + QString::number(pos));
        fmt.setWidth(target);
        fmt.setHeight(double(target) * art.height() / art.width());
        fmt.setToolTip(path);
        cursor.document()->addResource(QTextDocument::ImageResource, QUrl(fmt.name()), art);
        cursor.insertImage(fmt);
        if (!full && !fields["caption"].isEmpty()) {
            cursor.insertBlock(b, QTextCharFormat{});
            cursor.insertText(fields["caption"]);
        }
    }
};
} // namespace
PrintView::PrintView(Browser &owner, QWidget *parent) : QDialog(parent), browser(owner) {
    setWindowTitle("Approximate print preview");
    setObjectName("printPreview");
    resize(690, 750);
    QVBoxLayout *layout = new QVBoxLayout(this);
    auto note =
        new QLabel("Approximate PDF styling · Not a print proof. Page breaks, geometry, bleed, "
                   "headers, numbering, hyphenation and cropping are not simulated.");
    note->setWordWrap(true);
    layout->addWidget(note);
    profiles = new QComboBox;
    profiles->setAccessibleName("PDF profile");
    layout->addWidget(profiles);
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    view = new QTextEdit;
    view->setReadOnly(true);
    view->setAcceptDrops(false);
    view->setStyleSheet("QTextEdit { background:#242520; color:#e4ddc9; padding:24px; }");
    layout->addWidget(view);
    debounce.setSingleShot(true);
    connect(&debounce, &QTimer::timeout, this, [this] {
        if (isVisible())
            render();
    });
    auto schedule = [this] {
        if (isVisible())
            debounce.start(250);
    };
    connect(browser.preview->source, &RawEdit::edited, this, schedule);
    connect(browser.preview->source, &RawEdit::modeChanged, this, schedule);
    connect(profiles, &QComboBox::currentIndexChanged, this, schedule);
}
void PrintView::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    if (isVisible())
        debounce.start(250);
}
void PrintView::present() {
    debounce.stop();
    show();
    raise();
    activateWindow();
    render();
}
void PrintView::render() {
    auto editor = browser.preview->source;
    int scroll = editor->filename() == scene ? view->verticalScrollBar()->value() : 0;
    scene = editor->filename();
    // Discard cached image resources when changing scenes or profiles.
    view->setDocument(new QTextDocument(view));
    QSignalBlocker guard(profiles);
    auto selected = profiles->currentText();
    profiles->clear();
    QStringList issues;
    auto disk = browser.projectFiles().scan();
    for (auto &path : disk.children.value("export-profiles")) {
        if (!path.endsWith(".toml"))
            continue;
        try {
            auto t = toml::parse(content(browser, path).toStdString());
            if (str(t, "target") == "pdf")
                profiles->addItem(path);
        } catch (const toml::parse_error &) {
            issues << "Invalid profile · " + path;
        }
    }
    profiles->setCurrentText(selected);
    if (!profiles->count())
        return status->setText("No readable PDF profile. " + issues.join(" · "));
    if (!editor->isProse())
        return status->setText("Select a registered scene or dedication.");
    auto name = editor->filename();
    Projection p;
    auto markup = content(browser, "markup.toml");
    if (!p.parse(content(browser, name), Registry::read(markup)))
        return status->setText(p.error);
    try {
        auto profile = toml::parse(content(browser, profiles->currentText()).toStdString());
        auto registry = toml::parse(markup.toStdString());
        Renderer r{browser.projectFiles(), profile, issues, {}};
        Context body;
        body.text.setFontPointSize(11);
        if (auto t = profile["body"].as_table())
            r.apply(body, *t);
        if (!profile["body"]["font"] || !profile["body"]["font_size"] ||
            !profile["body"]["line_height"])
            r.warn("Incomplete PDF body settings");
        QTextCursor c(view->document());
        c.beginEditBlock();
        bool first = true, space = false;
        for (int i = 0; i < p.cells.size();) {
            auto &cell = p.cells[i];
            Context block = body;
            for (auto &tag : cell.blocks)
                r.style(block, tag);
            if (!first)
                c.insertBlock(block.block, block.text);
            else {
                c.setBlockFormat(block.block);
                c.setCharFormat(block.text);
            }
            first = false;
            if (!cell.marker.isEmpty()) {
                if (p.images.contains(i))
                    r.image(c, p.images.value(i), qMax(100, view->viewport()->width() - 18), i);
                else
                    c.insertText("— Page break —", block.text);
                ++i;
            } else {
                bool preserve =
                    !cell.blocks.empty() &&
                    registry["tags"][cell.blocks.last().toStdString()]["whitespace"].value_or(
                        std::string{}) == "preserve-lines";
                space = false;
                bool started = false;
                while (i < p.cells.size() && p.cells[i].marker.isEmpty() &&
                       p.cells[i].blocks == cell.blocks) {
                    if (p.text[i] == '\n') {
                        ++i;
                        if (i == p.cells.size() || p.text[i] == '\n' ||
                            !p.cells[i].marker.isEmpty() || p.cells[i].blocks != cell.blocks ||
                            p.cells[i].lo != p.cells[i - 1].hi)
                            break;
                        if (preserve) {
                            c.insertText(QString(QChar::LineSeparator), block.text);
                            space = started = false;
                        } else
                            space = started;
                        continue;
                    }
                    auto fmt = block;
                    auto tags = p.cells[i].tags;
                    for (auto &tag : tags)
                        r.style(fmt, tag);
                    QString run;
                    do {
                        QChar ch = p.text[i++];
                        if (ch == ' ' || ch == '\t')
                            space = started;
                        else {
                            if (space)
                                run += ' ';
                            space = false;
                            run += ch;
                            started = true;
                        }
                    } while (i < p.cells.size() && p.text[i] != '\n' &&
                             p.cells[i].marker.isEmpty() && p.cells[i].blocks == cell.blocks &&
                             p.cells[i].tags == tags);
                    c.insertText(run, fmt.text);
                }
            }
            while (i < p.text.size() && p.text[i] == '\n')
                ++i;
        }
        c.endEditBlock();
        view->verticalScrollBar()->setValue(scroll);
        status->setText(name + (r.warnings.empty() ? QString{} : " · " + r.warnings.join(" · ")));
    } catch (const toml::parse_error &) {
        status->setText("Invalid profile or markup configuration.");
    }
}
} // namespace rustaaja
