#include "app/preview.h"
#include <QBuffer>
#include <QImageReader>
#include <QLabel>
#include <QPainter>

#include <QStackedWidget>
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
    bar->setContentsMargins(14, 12, 14, 12);
    pathLabel = label();
    pathLabel->setObjectName("filePath");
    pathLabel->setMinimumWidth(1);
    pathLabel->setWordWrap(true);
    sizeLabel = label();
    sizeLabel->setObjectName("muted");
    bar->addWidget(pathLabel, 1);
    bar->addWidget(sizeLabel);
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
    source->setFrameShape(QFrame::NoFrame);
    view->addWidget(source);
    picture = new Picture;
    view->addWidget(picture);
    explain("Choose a file in the project tree.");
}
void Preview::updateSize(qint64 bytes) { sizeLabel->setText(sizeText(bytes)); }
void Preview::apply(const Settings &s) {
    auto theme = s.theme();
    source->setFont(s.font());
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
        source->setPlainText(decode(bytes));
    view->setCurrentWidget(source);
}
} // namespace rustaaja
