#pragma once
#include "project/files.h"
#include <QSet>
namespace rustaaja {
struct Registry {
    QSet<QString> inlines, blocks;
    QString error;
    static Registry read(const QByteArray &source);
    bool operator==(const Registry &) const = default;
};
struct BlockSpan {
    QString name;
    int start, first, last, stop;
};
// One entry per projected UTF-16 unit. Both halves of a surrogate and all
// units in a protected escape share the same half-open source interval.
struct Cell {
    int lo, hi;
    QStringList tags, blocks;
    QString marker;
};
struct TagToken {
    QString name;
    int offset;
    bool closing;
};
struct Projection {
    QMap<int, QMap<QString, QString>> images;
    QString text;
    QList<Cell> cells;
    QList<int> sourceNewlines; // Byte offsets, including hidden block delimiters.
    QString error;
    QList<BlockSpan> spans;
    QStringList assets;
    QString prose(int from = 0, int to = -1) const;
    int location(const QByteArray &source, int line, int column = 1) const;
    bool parse(const QByteArray &source, const Registry &registry,
               QList<TagToken> *tokens = nullptr);
    int position(int byte) const;
    int offset(int pos) const;
    bool boundary(int pos) const;
    QStringList affinity(int pos) const;
    QByteArray fragment(const QByteArray &source, int from, int to) const;
};

QByteArray escapeProse(QString text);
int leftEdge(const Projection &map, int a);
int rightEdge(const Projection &map, int b);
int startByte(const Projection &map, int a);
int endByte(const Projection &map, int b);
bool sameRegion(const Projection &map, int a, int b);
int proseWords(const QByteArray &source, const Registry &registry);
} // namespace rustaaja
