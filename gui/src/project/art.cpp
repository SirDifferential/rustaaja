#include "project/art.h"
#include "project/plan.h"
#include "project/projection.h"
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
namespace rustaaja {
QImage artwork(const QByteArray &bytes, int width) {
    bool png = bytes.startsWith("\x89PNG\r\n\x1a\n");
    if (!png && !bytes.startsWith("\xff\xd8\xff"))
        return {};
    QBuffer data;
    data.setData(bytes);
    data.open(QIODevice::ReadOnly);
    QImageReader reader(&data, png ? "png" : "jpeg");
    reader.setAutoDetectImageFormat(false);
    reader.setAutoTransform(false);
    auto size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > 32000000)
        return {};
    if (width > 0 && size.width() > width)
        reader.setScaledSize(size.scaled(width, 2048, Qt::KeepAspectRatio));
    return reader.read();
}
QByteArray Illustration::directive() const {
    auto attr = [](QString key, QString value) {
        return " " + key + "=\"" + value.replace("\\", "\\\\").replace("\"", "\\\"") + "\"";
    };
    QString token = "[image" + attr("src", path) + attr("alt", alt);
    if (layout == FullPage)
        token += attr("layout", "fullpage") + attr("crop", crop);
    else {
        if (layout == FullPageFit)
            token += attr("layout", "fullpage-fit");
        token += attr("width", QString::number(width) + "%");
        if (layout == Inline && !caption.isEmpty())
            token += attr("caption", caption);
    }
    auto bytes = (token + " /]").toUtf8();
    Projection parsed;
    if (!parsed.parse(bytes, {}) || parsed.assets != QStringList{path} || parsed.text.size() != 1)
        return {};
    return bytes;
}
QString Illustration::prepare(const ProjectFiles &files, QString external) const {
    if (directive().isEmpty())
        return "Check the image path and attributes.";
    constexpr int limit = 64 * 1024 * 1024;
    if (external.isEmpty()) {
        auto src = files.read(path, limit);
        if (!src.error.isEmpty())
            return src.error;
        return artwork(src.bytes).isNull() ? "Choose a readable PNG or JPEG up to 32 megapixels."
                                           : "";
    }
    QFileInfo selected(external);
    if (!selected.isAbsolute() || path != "assets/images/" + selected.fileName())
        return "Invalid import destination.";
    ProjectFiles folder(selected.absolutePath());
    auto src = folder.read(selected.fileName(), limit);
    if (!src.error.isEmpty())
        return src.error;
    if (artwork(src.bytes).isNull())
        return "Choose a readable PNG or JPEG up to 32 megapixels.";
    auto disk = files.scan();
    if (disk.entries.contains(path))
        return "That file already exists. Choose the existing file or rename the original.";
    FilePlan folders(files, disk);
    for (const QString dir : {"assets", "assets/images"})
        if (!disk.entries.contains(dir))
            folders.create(dir, true);
    auto error = folders.execute();
    if (error.isEmpty()) {
        Source missing;
        missing.missing = true;
        error = files.write(path, src.bytes, missing);
    }
    if (!error.isEmpty()) {
        auto rollback = folders.rollback();
        if (!rollback.isEmpty())
            error += "\nRollback failed · " + rollback;
    }
    return error;
}
} // namespace rustaaja
