#pragma once
#include "spelling/project.h"
#include <QCache>
#include <QRegularExpression>

namespace rustaaja {
using Ranges = QList<QPair<int, int>>;
struct Passage {
    QString text;
    int offset;
};
class SpellingWorker {
    Dictionary dictionary;
    QCache<QString, bool> cache{8192};
    bool attempted = false;

  public:
    SpellingOptions selection;
    QString error;
    qsizetype cachedWords() const { return cache.size(); }
    Ranges check(const QList<Passage> &passages) {
        if (!attempted) {
            attempted = true;
            const auto files = selection.resolve();
            error = files.affix.isEmpty()
                        ? "Dictionary unavailable. Choose a dictionary in Options."
                        : dictionary.load(files);
        }
        if (!error.isEmpty())
            return {};
        // Projection markers are U+FFFC. Hyphens and markers separate words.
        // Match alphanumeric tokens whole so numbers never leave stray suffixes.
        static const QRegularExpression token(
            R"([\p{L}\p{N}][\p{L}\p{M}\p{N}]*(?:['’][\p{L}\p{N}][\p{L}\p{M}\p{N}]*)*)");
        Ranges errors;
        static const QRegularExpression number(R"(\p{N})");
        for (const auto &[text, offset] : passages) {
            auto matches = token.globalMatch(text);
            while (matches.hasNext()) {
                const auto m = matches.next();
                if (m.capturedLength() > 100)
                    continue;
                auto word =
                    m.captured().normalized(QString::NormalizationForm_C).replace(u'’', u'\'');
                if (word.contains(number))
                    continue;
                auto known = cache.object(word);
                if (!known) {
                    auto accepted = dictionary.accepts(word);
                    if (!accepted)
                        return {};
                    known = new bool(*accepted);
                    cache.insert(word, known);
                }
                if (!*known)
                    errors.append({offset + int(m.capturedStart()), offset + int(m.capturedEnd())});
            }
        }
        return errors;
    }
};
} // namespace rustaaja
