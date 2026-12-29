#include "spelling/dictionary.h"
#include "spelling/project.h"
#include "spelling/worker.h"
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
    void initTestCase() {
        QCoreApplication::setOrganizationName("rustaaja");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder.path());
    }

    void workerCache() {
        SpellingWorker worker;
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(worker.check({{"word zzqxx", 0}}).size(), 1);
        qInfo() << "First English lookup including load (ms)" << timer.nsecsElapsed() / 1e6;
        QCOMPARE(worker.cachedWords(), 2);
        QCOMPARE(worker.check({{QString("word zzqxx ").repeated(2000), 0}}).size(), 2000);
        QCOMPARE(worker.cachedWords(), 2);
        for (int batch = 0; batch < 12; ++batch) {
            QString text;
            for (int i = 0; i < 1000; ++i) {
                text += "zzqxqz";
                for (int n = batch * 1000 + i; n; n /= 26)
                    text += QChar('a' + n % 26);
                text += ' ';
            }
            QCOMPARE(worker.check({{text, 0}}).size(), 1000);
            QCOMPARE(worker.cachedWords(), qMin(8192, 2 + (batch + 1) * 1000));
        }
        QCOMPARE(worker.check({{"word zzqxx", 10}}).first().first, 15);
        QCOMPARE(worker.cachedWords(), 8192);
    }

    void projectWords() {
        QTemporaryDir root;
        ProjectFiles files(root.path());
        ProjectDictionary project(files);
        project.ignore("Xzzqw");
        QVERIFY(project.accepts("xzzqw’s"));
        QVERIFY(!project.accepts("xzzqws"));
        QVERIFY(project.learn("Zzqw").isEmpty());
        QVERIFY(project.learn("zzqw").isEmpty());
        QVERIFY(project.learn("A’b").isEmpty());
        QVERIFY(project.learn("A'b").isEmpty());
        QVERIFY(project.learn("Éqw").isEmpty());
        QVERIFY(project.accepts("E\u0301QW"));
        QVERIFY(!project.learn("two words").isEmpty());
        QCOMPARE(files.read(".rustaaja-gui/dictionary.txt", 1024).bytes,
                 QByteArray("A’b\nZzqw\nÉqw\n"));
        QVERIFY(files.read(".rustaaja-gui/proofreading.toml", 1024).missing);
        ProjectDictionary reopened(files);
        QVERIFY(!reopened.accepts("xzzqw"));
        QVERIFY(!reopened.accepts("zzqw's"));
        QVERIFY(reopened.accepts("a'b"));
        auto next = reopened.options();
        next.words.clear();
        QVERIFY(reopened.save(next).isEmpty());
        QVERIFY(!reopened.accepts("zzqw"));
        QVERIFY(!project.learn("Change").isEmpty());
        QCOMPARE(files.read(".rustaaja-gui/dictionary.txt", 1024).bytes, QByteArray());
        project.refresh();
        QVERIFY(project.accepts("Xzzqw"));
        QVERIFY(!project.accepts("Zzqw"));
        project.locked = true;
        QVERIFY(!project.learn("Blocked").isEmpty());
        QVERIFY(!project.accepts("Blocked"));
        auto clear = project.options();
        clear.clearIgnored = true;
        QVERIFY(project.save(clear).isEmpty());
        QVERIFY(!project.hasIgnores());
    }

    void learnName() {
        QTemporaryDir root;
        ProjectFiles files(root.path());
        ProjectDictionary project(files);
        QVERIFY(project.learn("Nerguiin", Learn::Name).isEmpty());
        QVERIFY(project.learn("nerguiin", Learn::Name).isEmpty());
        QVERIFY(project.learn("Aurochs’", Learn::Name).isEmpty());
        QVERIFY(project.learn("Aurochs's", Learn::Name).isEmpty());
        QVERIFY(project.learn("Sul’s", Learn::Name).isEmpty());
        QVERIFY(project.learn("Suhr's", Learn::Name).isEmpty());
        QVERIFY(project.learn("Ti’Amtum’S", Learn::Name).isEmpty());
        QVERIFY(project.learn("Zagros'", Learn::Name).isEmpty());
        QVERIFY(!project.learn("'s", Learn::Name).isEmpty());
        QCOMPARE(files.read(".rustaaja-gui/dictionary.txt", 1024).bytes,
                 QByteArray("Aurochs\nNerguiin\nNerguiin's\nSuhr\nSuhr's\nSul\nSul's\n"
                            "Ti’Amtum\nTi’Amtum's\nZagros\n"));
        ProjectDictionary reopened(files);
        QVERIFY(reopened.accepts("Nerguiin"));
        QVERIFY(reopened.accepts("NERGUIIN’S"));
        QVERIFY(!reopened.accepts("Nerguiins"));
        QVERIFY(reopened.accepts("Aurochs"));
        QVERIFY(!reopened.accepts("Aurochs's"));
        QVERIFY(reopened.accepts("Sul's"));
        QVERIFY(reopened.accepts("Sul"));
        QVERIFY(reopened.accepts("Ti'Amtum’s"));
        auto next = reopened.options();
        next.words.remove("nerguiin's");
        QVERIFY(reopened.save(next).isEmpty());
        QVERIFY(!reopened.accepts("Nerguiin’s"));
        QVERIFY(reopened.accepts("Nerguiin"));
    }

    void learnWordThenName() {
        SpellingOptions draft;
        QVERIFY(draft.add("Sul’s", Learn::Word).isEmpty());
        QCOMPARE(draft.words.values(), QStringList{"Sul’s"});
        QVERIFY(draft.add("Sul's", Learn::Name).isEmpty());
        QCOMPARE(draft.words.values(), QStringList({"Sul", "Sul’s"}));
    }

    void readOnlyDictionary() {
        QTemporaryDir root;
        ProjectFiles files(root.path());
        QVERIFY(files.ensureStatsDirectory().isEmpty());
        auto path = root.filePath(".rustaaja-gui/dictionary.txt");
        write(path, "Existing\n");
        QVERIFY(QFile::setPermissions(path, QFileDevice::ReadOwner));
        ProjectDictionary project(files);
        QVERIFY(!project.learn("Blocked").isEmpty());
        QVERIFY(!project.accepts("Blocked"));
        QVERIFY(project.accepts("Existing"));
        QCOMPARE(files.read(".rustaaja-gui/dictionary.txt", 1024).bytes, "Existing\n");
    }

    void customDictionary() {
        QTemporaryDir a, b;
        ProjectFiles first(a.path()), second(b.path());
        ProjectDictionary other(second);
        auto pair = files("local custom");
        write(pair.affix, "SET UTF-8\n");
        write(pair.words, "1\nzzqxx\n");
        ProjectDictionary project(first);
        auto next = project.options();
        next.id = pair.name();
        next.custom = pair.affix;
        QCOMPARE(project.save(next), QString());
        const auto config = first.read(".rustaaja-gui/proofreading.toml", 1024).bytes;
        QVERIFY(config.contains("local custom"));
        QVERIFY(!config.contains(folder.path().toUtf8()));
        ProjectDictionary reopened(first);
        QCOMPARE(reopened.options().resolve().affix, pair.affix);
        QCOMPARE(other.options().id, "en_US");
        QVERIFY(other.options().custom.isEmpty());
        QVERIFY(QFile::remove(pair.words));
        Dictionary checker;
        QVERIFY(!checker.load(reopened.options().resolve()).isEmpty());
        QVERIFY(!checker.accepts("word").has_value());
        next = reopened.options();
        next.id = "en_US";
        next.custom.clear();
        QCOMPARE(reopened.save(next), QString());
        QVERIFY(ProjectDictionary(first).options().custom.isEmpty());
    }

    void failedDictionarySave() {
        QTemporaryDir root;
        auto pair = files("rollback");
        write(pair.affix, "SET UTF-8\n");
        write(pair.words, "1\nzzqw\n");
        ProjectFiles broken(root.path(), [](QString path) -> QString {
            return path.endsWith("dictionary.txt") ? "disk full" : "";
        });
        ProjectDictionary project(broken);
        auto next = project.options();
        next.id = pair.name();
        next.custom = pair.affix;
        QVERIFY(next.add("Zzzq").isEmpty());
        QCOMPARE(project.save(next), "disk full");
        QVERIFY(!project.accepts("Zzzq"));
        QVERIFY(broken.read(".rustaaja-gui/proofreading.toml", 1024).missing);
        QVERIFY(broken.read(".rustaaja-gui/dictionary.txt", 1024).missing);
        write(root.filePath(".rustaaja-gui/dictionary.txt"), "invalid word\n");
        project.refresh();
        QVERIFY(!project.learn("Zzzq").isEmpty());
        QCOMPARE(broken.read(".rustaaja-gui/dictionary.txt", 1024).bytes, "invalid word\n");
    }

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
