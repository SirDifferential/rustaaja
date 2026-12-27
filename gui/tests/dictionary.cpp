#include "spelling/dictionary.h"
#include <QtTest>
using namespace rustaaja;

class DictionaryTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder;
    DictionaryFiles files(const QString &name) {
        return {folder.filePath(name + ".aff"), folder.filePath(name + ".dic")};
    }
    void write(const QString &path, const QByteArray &data) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }

  private slots:
    void english() {
        Dictionary dictionary;
        auto files = DictionaryFiles::defaultEnglish();
        QString error = dictionary.load(files);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(files.name(), "en_US");
        QVERIFY(dictionary.accepts("dictionary") == true);
        QVERIFY(dictionary.accepts("dictionnarry") == false);
    }

    void discovery() {
        const auto previous = qgetenv("XDG_DATA_HOME");
        const auto path = folder.filePath("hunspell");
        QVERIFY(QDir().mkpath(path));
        write(path + "/en_US.aff", "SET UTF-8\n");
        write(path + "/en_US.dic", "1\nword\n");
        write(path + "/missing.aff", "SET UTF-8\n");
        qputenv("XDG_DATA_HOME", folder.path().toUtf8());
        const auto found = DictionaryFiles::installed();
        const auto selected = DictionaryFiles::defaultEnglish();
        if (previous.isNull())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", previous);
        QCOMPARE(selected.words, path + "/en_US.dic");
        for (const auto &pair : found)
            QVERIFY(pair.affix != path + "/missing.aff");
    }

    void switching() {
        Dictionary dictionary;
        QVERIFY(!dictionary.accepts("café").has_value());
        auto first = files("first"), second = files("other Å.test");
        write(first.affix, "SET UTF-8\n");
        write(first.words, "1\ncafé\n");
        write(second.affix, "SET UTF-8\n");
        write(second.words, "1\ncoffee\n");
        QVERIFY(dictionary.load(first).isEmpty());
        QVERIFY(dictionary.accepts("café") == true);
        QVERIFY(dictionary.accepts("coffee") == false);
        QVERIFY(dictionary.load(second).isEmpty());
        QVERIFY(dictionary.accepts("coffee") == true);
        QVERIFY(dictionary.accepts("café") == false);
        QVERIFY(!dictionary.load({first.affix, second.words}).isEmpty());
        QVERIFY(!dictionary.accepts("coffee").has_value());
    }

    void invalid() {
        Dictionary dictionary;
        auto pair = files("invalid");
        QVERIFY(!dictionary.load({}).isEmpty());
        QVERIFY(!dictionary.load(pair).isEmpty());
        write(pair.words, "1\nword\n");
        QVERIFY(!dictionary.load(pair).isEmpty());
        write(pair.affix, "SET ISO8859-1\n");
        QVERIFY(dictionary.load(pair).contains("UTF-8"));
        write(pair.affix, "SET UTF-8\n");
        for (auto data : {"", "0\n", "1\n", "word\n", "1\ncaf\xe9\n"}) {
            write(pair.words, data);
            QVERIFY(!dictionary.load(pair).isEmpty());
            QVERIFY(!dictionary.accepts("word").has_value());
        }
    }
};
QTEST_GUILESS_MAIN(DictionaryTest)
#include "dictionary.moc"
