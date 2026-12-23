#pragma once
#include "project/files.h"
#include <atomic>
namespace rustaaja {
struct OutputFile {
    QString path;
    Entry entry;
    quint64 device = 0, directory = 0;
    bool operator==(const OutputFile &) const = default;
};
// Keep the temporary file in an anchored directory until the GUI has
// rechecked the source generation and cancellation state.
class Delivery {
    int dir = -1;
    QByteArray temporary;
    Entry staged;
    static QString inspect(const QString &path, OutputFile &out);

  public:
    OutputFile source, destination;
    std::atomic_bool cancelled = false;
    Delivery(OutputFile artifact, OutputFile target) : source(artifact), destination(target) {}
    ~Delivery();
    static QString choose(QString root, QString path, QString target, OutputFile &out);
    static QString published(QString root, QString relative, QString target, OutputFile &out);
    QString stage();
    QString commit();
};
} // namespace rustaaja
