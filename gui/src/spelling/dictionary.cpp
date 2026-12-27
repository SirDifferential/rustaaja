#include "spelling/dictionary.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <hunspell.h>

namespace rustaaja {
QString DictionaryFiles::name() const { return QFileInfo(affix).completeBaseName(); }

QList<DictionaryFiles> DictionaryFiles::installed() {
    QList<DictionaryFiles> result;
    for (const auto &root : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
        for (const auto &folder : {"hunspell", "myspell/dicts", "myspell"}) {
            QDir dir(QDir(root).filePath(folder));
            for (const auto &file : dir.entryInfoList({"*.aff"}, QDir::Files | QDir::Readable | QDir::CaseSensitive)) {
                QFileInfo words(dir.filePath(file.completeBaseName() + ".dic"));
                if (words.isFile() && words.isReadable())
                    result.append(DictionaryFiles{file.absoluteFilePath(), words.absoluteFilePath()});
            }
        }
    }
    return result;
}

DictionaryFiles DictionaryFiles::defaultEnglish() {
    for (const auto &files : installed())
        if (files.name() == "en_US")
            return files;
    return {};
}

Dictionary::Dictionary() : engine(nullptr, Hunspell_destroy) {}
Dictionary::~Dictionary() = default;

QString Dictionary::load(const DictionaryFiles &files) {
    engine.reset();
    if (files.affix.isEmpty() && files.words.isEmpty())
        return "No US English dictionary found. Install hunspell-en-us or choose a dictionary.";
    const QFileInfo aff(files.affix), dic(files.words);
    if (aff.suffix() != "aff" || dic.suffix() != "dic" || aff.absolutePath() != dic.absolutePath() ||
        aff.completeBaseName() != dic.completeBaseName())
        return "Choose matching .aff and .dic files in the same folder.";

    // Hunspell can return a usable-looking object even when it could not read the word list.
    QFile rules(files.affix), words(files.words);
    if (!aff.isFile() || !dic.isFile() || !rules.open(QIODevice::ReadOnly) || !words.open(QIODevice::ReadOnly))
        return "Cannot read dictionary files for " + files.affix;

    QByteArray encoding;
    while (!rules.atEnd()) {
        auto line = rules.readLine();
        if (!line.isValidUtf8() || line.contains('\0'))
            return "Invalid UTF-8 rules in " + files.affix;
        if (!encoding.isEmpty())
            continue;
        line = line.simplified();
        if (line.startsWith("\xef\xbb\xbf"))
            line.remove(0, 3);
        if (line.startsWith("SET "))
            encoding = line.split(' ').at(1).toUpper();
    }
    if (encoding != "UTF-8")
        return "Only UTF-8 Hunspell dictionaries are supported. Check SET in " + files.affix;
    auto header = words.readLine().trimmed();
    if (header.startsWith("\xef\xbb\xbf"))
        header.remove(0, 3);
    bool hasWords = false;
    while (!words.atEnd()) {
        auto line = words.readLine();
        if (!line.isValidUtf8() || line.contains('\0'))
            return "Invalid UTF-8 word list in " + files.words;
        hasWords = hasWords || !line.trimmed().isEmpty();
    }
    if (header.toInt() <= 0 || !hasWords)
        return "Missing word count or empty word list in " + files.words;
    if (rules.error() != QFile::NoError || words.error() != QFile::NoError)
        return "Failed to read dictionary files for " + files.affix;

    engine.reset(
        Hunspell_create(QFile::encodeName(files.affix).constData(), QFile::encodeName(files.words).constData()));
    if (!engine || QByteArray(Hunspell_get_dic_encoding(engine.get())).toUpper() != "UTF-8") {
        engine.reset();
        return "Hunspell could not load UTF-8 rules from " + files.affix;
    }
    return {};
}

std::optional<bool> Dictionary::accepts(const QString &word) const {
    if (!engine || word.isEmpty() || word.contains(QChar::Null))
        return std::nullopt;
    return Hunspell_spell(engine.get(), word.toUtf8().constData()) != 0;
}
} // namespace rustaaja
