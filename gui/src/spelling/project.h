#pragma once
#include "project/files.h"
#include "spelling/dictionary.h"
#include <QObject>
#include <QSet>

namespace rustaaja {
enum class Learn { Word, Name };
QString learnedForm(QString word, Learn kind);

struct SpellingOptions {
    QString id = "en_US", custom;
    QMap<QString, QString> words;
    bool clearIgnored = false;
    quint64 version = 0;
    QString add(const QString &input, Learn kind = Learn::Word);
    bool accepts(const QString &word, const QSet<QString> &ignored) const;
    DictionaryFiles resolve() const;
};

class ProjectDictionary : public QObject {
    Q_OBJECT
    const ProjectFiles &files;
    QString preference, savedPath;
    Source config, entries;
    SpellingOptions current;
    QSet<QString> ignored;

  public:
    explicit ProjectDictionary(const ProjectFiles &files);
    bool locked = false;
    QString configError, wordsError, lookupError;
    void refresh();
    const SpellingOptions &options() const { return current; }
    bool accepts(const QString &word) const { return current.accepts(word, ignored); }
    const QSet<QString> &ignoredWords() const { return ignored; }
    bool hasIgnores() const { return !ignored.isEmpty(); }
    void ignore(const QString &word);
    QString learn(const QString &word, Learn kind = Learn::Word);
    QString save(SpellingOptions next);

  signals:
    void changed(bool dictionaryChanged);
};
} // namespace rustaaja
