#include "../PackImport.h"

#include <QDir>
#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
#include <filesystem>

// Run this executable as the child CLI. It has no access to a real engine.
static int fixture(const QStringList &args, const QString &root) {
    const QString folder = root + "/user/sounds";
    if (args == QStringList{"list"}) {
        if (QFile::exists(root + "/full")) {
            QTextStream names(stdout);
            for (int i = 0; i < 512; ++i) names << "pack-" << i << '\n';
        }
        if (QFile::exists(root + "/alias")) QTextStream(stdout) << "CLICK" << Qt::endl;
        return 0;
    }
    if (args == QStringList{"paths", "--json"}) {
        QJsonObject paths{{"schema_version", 1}, {"user_sounds_dir", folder},
                          {"bundled_sounds_dirs", QJsonArray{QDir().relativeFilePath(root + "/bundled")}},
                          {"package_private_root", QJsonValue::Null}};
        if (QFile::exists(root + "/store")) paths["package_private_root"] = root;
        if (QFile::exists(root + "/overlap")) paths["bundled_sounds_dirs"] = QJsonArray{QDir::tempPath()};
        if (QFile::exists(root + "/parent")) paths["bundled_sounds_dirs"] = QJsonArray{root + "/user"};
        QTextStream(stdout) << QJsonDocument(paths).toJson();
        return 0;
    }
    if (args.size() != 2 || args.first() != "validate-pack") return 2;
    const QString staged = args.last();
    if (!QFile::exists(staged + "/config.json") || !QFile::exists(staged + "/sound.ogg")
        || QFile::exists(root + "/invalid")) return 1;
    if (QFile::exists(root + "/race") && !QDir().mkpath(folder + "/Click")) return 3;
    if (QFile::exists(root + "/bundle-race") && !QDir().mkpath(root + "/bundled/Click")) return 3;
    QTextStream(stdout) << "Sound pack is valid: " << staged << Qt::endl;
    return 0;
}

class PackImportTest : public QObject {
    Q_OBJECT
    QTemporaryDir root;
    const QString source = root.filePath("Click");
    const QString destination = root.filePath("user/sounds/Click");
    QUrl opened;
    Q_INVOKABLE void recordFolder(const QUrl &url) { opened = url; }

    static void write(const QString &path, const QByteArray &bytes) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }

    static QByteArray read(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

private slots:
    void initTestCase() {
        QVERIFY(root.isValid());
        QDesktopServices::setUrlHandler("file", this, "recordFolder");
        qputenv("KLICKY_IMPORT_FIXTURE", root.path().toUtf8());
        QVERIFY(QDir().mkpath(source));
        write(source + "/config.json", "{}");
        write(source + "/sound.ogg", "audio");
        write(source + "/LICENSE.md", "recording credit");
    }

#ifdef Q_OS_WIN
    void usesWindowsDiscoveryRules() {
        PackImport importer(QCoreApplication::applicationFilePath());
        for (const QString marker : {"full", "alias"}) {
            write(root.filePath(marker), "1");
            importer.check(QUrl::fromLocalFile(source));
            QTRY_VERIFY(!importer.busy());
            QVERIFY(!importer.ready());
            QVERIFY(QFile::remove(root.filePath(marker)));
        }
        QVERIFY(!QFile::exists(destination));
    }
#endif

    void requiresValidationAndConfirmation() {
        PackImport importer(QCoreApplication::applicationFilePath());
        const QUrl url = QUrl::fromLocalFile(source);
        write(root.filePath("invalid"), "1");
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QVERIFY(QFile::remove(root.filePath("invalid")));
        importer.check(url);
        QTRY_VERIFY(importer.ready());
        importer.reset();
        importer.add();
        QVERIFY(!importer.busy());
        QVERIFY(!QFile::exists(root.filePath("user")));
    }

    void rejectsUnsafeOrAmbiguousSources() {
        PackImport importer(QCoreApplication::applicationFilePath());
        const QUrl url = QUrl::fromLocalFile(source);
        write(root.filePath("store"), "1");
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QVERIFY(QFile::remove(root.filePath("store")));
        QVERIFY(QDir().mkpath(source + "/nested"));
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QVERIFY(QDir().rmdir(source + "/nested"));
        std::error_code ec;
        std::filesystem::create_hard_link(QFileInfo(source + "/LICENSE.md").filesystemFilePath(),
                                          QFileInfo(source + "/alias").filesystemFilePath(), ec);
        QVERIFY(!ec);
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QVERIFY(QFile::remove(source + "/alias"));
#ifndef Q_OS_WIN
        QVERIFY(QFile::link(source + "/LICENSE.md", source + "/linked"));
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QVERIFY(QFile::remove(source + "/linked"));
#endif
        QVERIFY(QDir().mkpath(root.filePath("bundled/Click")));
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QVERIFY(QDir().rmdir(root.filePath("bundled/Click")));
        QVERIFY(!QFile::exists(destination));
    }

    void keepsStagingPrivateAndRespectsAnotherWriter() {
        PackImport importer(QCoreApplication::applicationFilePath());
        const QUrl url = QUrl::fromLocalFile(source);
        write(root.filePath("overlap"), "1");
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QVERIFY(QFile::remove(root.filePath("overlap")));
        write(root.filePath("parent"), "1");
        importer.check(url);
        QTRY_VERIFY(importer.ready());
        importer.add();
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.added());
        QVERIFY(QFile::remove(root.filePath("parent")));
        QLockFile lock(root.filePath("user/.klicky-import.lock"));
        QVERIFY(lock.tryLock());
        importer.check(url);
        QTRY_VERIFY(importer.ready());
        importer.add();
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.added());
        QVERIFY(!QFile::exists(destination));
    }

    void rechecksCompanionsAndNeverReplacesAnEmptyFolder() {
        PackImport importer(QCoreApplication::applicationFilePath());
        const QUrl url = QUrl::fromLocalFile(source);
        importer.check(url);
        QTRY_VERIFY(importer.ready());
        write(source + "/LICENSE.md", "revised credit");
        importer.add();
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.added());
        QVERIFY(!QFile::exists(destination));
        importer.check(url);
        QTRY_VERIFY(importer.ready());
        write(root.filePath("bundle-race"), "1");
        importer.add();
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.added());
        QVERIFY(!QFile::exists(destination));
        QVERIFY(QDir().rmdir(root.filePath("bundled/Click")));
        QVERIFY(QFile::remove(root.filePath("bundle-race")));
        importer.check(url);
        QTRY_VERIFY(importer.ready());
        write(root.filePath("race"), "1");
        importer.add();
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.added());
        QVERIFY(QDir(destination).exists());
        QVERIFY(QDir(destination).isEmpty());
        QVERIFY(QDir().rmdir(destination));
        QVERIFY(QFile::remove(root.filePath("race")));
    }

    void installsOnlyTheReviewedCopy() {
        PackImport importer(QCoreApplication::applicationFilePath());
        const QUrl url = QUrl::fromLocalFile(source);
        const auto library = root.filePath("user/sounds");
        QVERIFY(QDir().mkpath(library));
        importer.check(url);
        QTRY_VERIFY(importer.ready());
        const auto confirmation = importer.message();
        importer.openFolder();
        QTRY_VERIFY(!importer.busy());
        QCOMPARE(opened, QUrl::fromLocalFile(library));
        QVERIFY(importer.ready());
        QCOMPARE(importer.message(), confirmation);
        importer.add();
        QTRY_VERIFY(importer.added());
        const auto success = importer.message();
        importer.openFolder();
        QTRY_VERIFY(!importer.busy());
        QVERIFY(importer.added());
        QCOMPARE(importer.message(), success);
        for (const QString name : {"/config.json", "/sound.ogg", "/LICENSE.md"}) {
            QVERIFY(!read(source + name).isEmpty());
            QCOMPARE(read(source + name), read(destination + name));
        }
        write(source + "/sound.ogg", "new");
        importer.check(url);
        QTRY_VERIFY(!importer.busy());
        QVERIFY(!importer.ready());
        QCOMPARE(read(destination + "/sound.ogg"), QByteArray("audio"));
        QVERIFY(!QFile::exists(root.filePath("user/config.toml")));
    }

    void cleanupTestCase() {
        QDesktopServices::unsetUrlHandler("file");
    }
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto path = qEnvironmentVariable("KLICKY_IMPORT_FIXTURE");
    if (!path.isEmpty()) return fixture(app.arguments().mid(1), path);
    PackImportTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "PackImportTest.moc"
