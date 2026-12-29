#include "app/preview.h"
#include <QApplication>
#include <QBuffer>
#include <QImageReader>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>

#include <QStackedWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace rustaaja {
class Picture : public QWidget {
  public:
    QImage image;
    void paintEvent(QPaintEvent *) override {
        if (image.isNull())
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        QRect frame({}, image.size().scaled(size(), Qt::KeepAspectRatio));
        frame.moveCenter(rect().center());
        p.drawImage(frame, image);
    }
};
namespace {
QFrame *divider() {
    auto line = new QFrame;
    line->setFixedSize(1, 22);
    line->setStyleSheet("background: #527060;");
    return line;
}
QLabel *label() {
    auto l = new QLabel;
    l->setTextFormat(Qt::PlainText);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}
QString sizeText(qint64 bytes) {
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeIecFormat);
}
} // namespace
Preview::Preview() {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto bar = new QHBoxLayout;
    bar->setContentsMargins(10, 8, 10, 8);
    bar->setSpacing(6);
    pathLabel = label();
    pathLabel->setObjectName("filePath");
    pathLabel->setMinimumWidth(1);
    pathLabel->setWordWrap(true);
    sizeLabel = label();
    sizeLabel->setObjectName("muted");
    layout->addLayout(bar);
    view = new QStackedWidget;
    view->setObjectName("page");
    view->setAttribute(Qt::WA_StyledBackground);
    layout->addWidget(view);
    message = label();
    message->setAlignment(Qt::AlignCenter);
    message->setWordWrap(true);
    message->setMargin(18);
    view->addWidget(message);
    source = new RawEdit;
    // At narrow widths only the style shortcuts go into toolbar overflow.
    auto editing = new QWidget;
    formatRow = new QHBoxLayout(editing);
    formatRow->setContentsMargins(0, 0, 0, 0);
    formatRow->setSpacing(6);
    auto formats = new QToolBar;
    formats->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    formatRow->addWidget(formats);
    bar->addWidget(editing);
    auto separator = divider();
    separator->hide();
    bar->addWidget(separator);
    auto spelling = new QWidget;
    auto controls = new QHBoxLayout(spelling);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(4);
    controls->addWidget(new QLabel("Spelling"));
    for (bool forward : {false, true}) {
        auto button = new QToolButton;
        button->setObjectName(forward ? "nextSpelling" : "previousSpelling");
        button->setText(forward ? "→" : "←");
        button->setStyleSheet("font-size: 18px; min-width: 28px; min-height: 26px;");
        button->setAccessibleName(forward ? "Next spelling error" : "Previous spelling error");
        button->setToolTip(button->accessibleName() +
                           (forward ? "\nCtrl+click for the next file with spelling errors"
                                    : "\nCtrl+click for the previous file with spelling errors"));
        button->setFocusPolicy(Qt::TabFocus);
        connect(button, &QToolButton::clicked, this, [this, forward] {
            source->stepSpelling(forward,
                                 QApplication::keyboardModifiers().testFlag(Qt::ControlModifier));
        });
        controls->addWidget(button);
    }
    spelling->hide();
    bar->addWidget(spelling);
    bar->addWidget(pathLabel, 1);
    bar->addStretch();
    bar->addWidget(sizeLabel);
    auto style = new QPushButton;
    style->setText("Style");
    auto menu = new QMenu(style);
    style->setMenu(menu);
    auto mode = new QPushButton;
    mode->setObjectName("editorMode");
    bar->addWidget(mode);
    formats->setObjectName("formatBar");
    formats->setWindowTitle("Formatting");
    formats->setStyleSheet(R"(
        QToolBar { border: none; padding: 0; spacing: 2px; }
        QToolButton { border: 1px solid transparent; border-radius: 4px; padding: 6px 4px; min-width: 14px; }
    )");
    formats->setToolButtonStyle(Qt::ToolButtonTextOnly);
    formats->addWidget(style);

    auto apply = [this](const QString &name) {
        if (!source->isFormatted() || source->isReadOnly())
            return;
        source->toggle(name);
        source->setFocus();
    };
    auto shortcut = [formats, apply](QString name, QString text, bool block = false) {
        auto action = formats->addAction(name, [apply, name] { apply(name); });
        action->setIconText(text);
        action->setToolTip(name);
        auto button = formats->widgetForAction(action);
        button->setAccessibleName(name);
        auto font = button->font();
        font.setItalic(name == "emphasis");
        font.setBold(name == "strong");
        font.setUnderline(name == "underline");
        font.setStrikeOut(name == "strikethrough");
        button->setFont(font);
        return qMakePair(action, block);
    };
    const QList shortcuts = {shortcut("emphasis", "I"),
                             shortcut("strong", "B"),
                             shortcut("smallcaps", "Aᴀ"),
                             shortcut("underline", "U"),
                             shortcut("strikethrough", "S"),
                             shortcut("superscript", "x²"),
                             shortcut("subscript", "x₂"),
                             shortcut("epigraph", "Epigraph", true),
                             shortcut("quotation", "Quote", true),
                             shortcut("letter", "Letter", true),
                             shortcut("verse", "Verse", true)};

    auto image = formats->addAction("Insert image…", source, &RawEdit::imageRequested);
    image->setIconText("Image");
    image->setToolTip("Insert image");
    formats->widgetForAction(image)->setAccessibleName("Insert image");

    auto error = label();
    error->setWordWrap(true);
    error->setObjectName("warning");
    error->setStyleSheet("padding:4px 14px");
    layout->insertWidget(1, error);
    error->hide();
    editing->hide();
    mode->hide();
    connect(mode, &QPushButton::clicked, this, [this] { source->mode(!source->isFormatted()); });
    connect(source, &RawEdit::modeChanged, this, [=, this](const QString &reason) {
        pathLabel->setVisible(!source->isProse());
        sizeLabel->setVisible(!source->isProse());
        mode->setVisible(source->isProse());
        const bool canCheck =
            source->isFormatted() && source->filename().endsWith(".txt", Qt::CaseInsensitive);
        spelling->setVisible(canCheck);
        separator->setVisible(canCheck && !source->isReadOnly());
        mode->setText(source->isFormatted() ? "Show source" : "Show formatted");
        editing->setVisible(source->isFormatted() && !source->isReadOnly());
        const auto tags = source->registry();
        for (auto [action, block] : shortcuts)
            action->setVisible((block ? tags.blocks : tags.inlines).contains(action->text()));
        error->setVisible(!reason.isEmpty());
        error->setText("Raw source · " + reason +
                       " · Correct the source and retry Show formatted.");
    });
    connect(menu, &QMenu::aboutToShow, this, [this, menu, apply, image] {
        menu->clear();
        auto tags = source->registry();
        auto add = [this, menu, apply](QString kind, const QSet<QString> &names) {
            if (names.empty())
                return;
            menu->addSection(kind);
            auto sorted = names.values();
            sorted.sort();
            for (auto name : sorted)
                menu->addAction(name, this, [apply, name] { apply(name); });
        };
        add("Inline", tags.inlines);
        add("Paragraph", tags.blocks);
        menu->addSeparator();
        menu->addAction(image);
        menu->addAction("Insert page break", source, &RawEdit::pageBreak);
        menu->addAction("Directive properties…", source, &RawEdit::directiveProperties);
    });
    source->setFrameShape(QFrame::NoFrame);
    view->addWidget(source);
    picture = new Picture;
    view->addWidget(picture);
    explain("Choose a file in the project tree.");
}
void Preview::addPrintPreview(QAction *action) {
    action->setIconText("Preview");
    action->setToolTip("Approximate print preview");
    auto button = new QToolButton;
    button->setObjectName("previewButton");
    button->setDefaultAction(action);
    button->setAutoRaise(true);
    button->setAccessibleName(action->toolTip());
    formatRow->addWidget(divider());
    formatRow->addWidget(button);
}
void Preview::updateSize(qint64 bytes) { sizeLabel->setText(sizeText(bytes)); }
void Preview::apply(const Settings &s) {
    auto theme = s.theme();
    source->setPageColor(theme.page);
    auto font = s.font();
    font.setPointSize(s.size + s.zoomSteps);
    source->setFont(font);
    source->justify(s.justify);
    source->setLineWrapMode(s.wrap ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
    source->setStyleSheet(
        QString("QTextEdit{padding:18px "
                "%1px;background:%2;color:%3;selection-background-color:%4;selection-color:%5;}")
            .arg(s.gutter)
            .arg(theme.page.name(), theme.ink.name(), theme.selection.name(),
                 theme.selected.name()));
}
void Preview::explain(const QString &reason) {
    message->setText(reason);
    view->setCurrentWidget(message);
}
void Preview::showFile(const ProjectFiles &files, const QString &path, Entry entry,
                       Documents *store, bool manuscript, bool locked) {
    source->remember();
    source->bind(nullptr, {}, true);
    picture->image = {};
    pathLabel->setText(path);
    sizeLabel->clear();
    if (store) {
        auto b = store->find(path);
        if (b && b->dirty()) {
            sizeLabel->setText(sizeText(b->bytes.size()));
            source->bind(store, path, locked);
            view->setCurrentWidget(source);
            return;
        }
    }
    if (path.isEmpty())
        return explain("Choose a file in the project tree.");
    if (entry.type != Entry::File)
        return explain(entry.type == Entry::Missing ? "This registered file is missing."
                                                    : "Cannot open links or special files.");
    sizeLabel->setText(sizeText(entry.size));
    auto data = files.read(path, 64 * 1024 * 1024);
    if (data.missing)
        return explain("This file is missing.");
    if (!data.error.isEmpty())
        return explain(data.error);
    auto &bytes = data.bytes;
    sizeLabel->setText(sizeText(bytes.size()));
    const bool png = bytes.startsWith("\x89PNG\r\n\x1a\n"), jpeg = bytes.startsWith("\xff\xd8\xff");
    if (png || jpeg) {
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, png ? "png" : "jpeg");
        reader.setAutoDetectImageFormat(false);
        reader.setAutoTransform(true);
        auto size = reader.size();
        if (size.isEmpty() || qint64(size.width()) * size.height() > 32000000)
            return explain("Invalid image or image too large to preview.");
        auto target = size.boundedTo(QSize(4096, 4096));
        if (target != size)
            reader.setScaledSize(size.scaled(target, Qt::KeepAspectRatio));
        auto image = reader.read();
        if (image.isNull())
            return explain("Cannot decode this image.");
        picture->image = std::move(image);
        picture->update();
        view->setCurrentWidget(picture);
        return;
    }
    const auto ext = path.section('.', -1).toLower();
    if (QStringList{"jpg", "jpeg", "png", "gif", "webp", "bmp", "tiff", "svg", "pdf", "ttf", "otf",
                    "zip", "odt", "epub"}
            .contains(ext))
        return explain("Cannot preview this file. Supported images are PNG and JPEG.");
    if (bytes.size() > 8 * 1024 * 1024)
        return explain("Text exceeds the 8 MiB preview limit.");
    if (!bytes.isValidUtf8())
        return explain("Cannot open this file as UTF-8. It may be binary or contain invalid text.");
    for (unsigned char c : bytes)
        if (c < 32 && c != '\n' && c != '\r' && c != '\t')
            return explain("Cannot preview binary data.");
    if (!editableText(bytes))
        return explain("Unsupported control characters or line endings.");
    if (store) {
        store->load(path, data, manuscript);
        source->bind(store, path, locked);
    } else
        source->setDisplayText(decode(bytes));
    view->setCurrentWidget(source);
}
} // namespace rustaaja
