#pragma once
#include <QList>
#include <QString>
#include <memory>
#include <optional>

struct Hunhandle;

namespace rustaaja {
struct DictionaryFiles {
    QString affix, words;
    QString name() const;
    static QList<DictionaryFiles> installed();
    static DictionaryFiles defaultEnglish();
};

// Own one instance per worker. A failed switch disables lookup until a successful load.
class Dictionary {
  public:
    Dictionary();
    ~Dictionary();
    QString load(const DictionaryFiles &files);
    std::optional<bool> accepts(const QString &word) const;

  private:
    std::unique_ptr<Hunhandle, void (*)(Hunhandle *)> engine;
};
} // namespace rustaaja
