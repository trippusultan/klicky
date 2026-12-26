#include "PackImport.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtConcurrent/QtConcurrentRun>
#include <filesystem>
#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <fcntl.h>
#include <stdio.h>
#endif

namespace {
bool publishFolder(const QString &from, const QString &to) {
    // A check followed by an ordinary POSIX rename could replace an empty folder.
#ifdef Q_OS_WIN
    return MoveFileW(QDir::toNativeSeparators(from).toStdWString().c_str(),
                     QDir::toNativeSeparators(to).toStdWString().c_str());
#elif defined(Q_OS_MACOS)
    return renamex_np(QFile::encodeName(from), QFile::encodeName(to), RENAME_EXCL) == 0;
#elif defined(Q_OS_LINUX)
    return renameat2(AT_FDCWD, QFile::encodeName(from), AT_FDCWD, QFile::encodeName(to),
                     RENAME_NOREPLACE) == 0;
#else
    return false;
#endif
}

bool linked(const QFileInfo &info) {
#ifdef Q_OS_WIN
    const auto path = QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString();
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return info.isShortcut() || (attributes != INVALID_FILE_ATTRIBUTES
                                 && (attributes & FILE_ATTRIBUTE_REPARSE_POINT));
#else
    return info.isSymbolicLink();
#endif
}

bool localPath(const QString &path) {
    const auto clean = QDir::fromNativeSeparators(path);
    return !clean.startsWith("//") && !clean.startsWith(':') && QDir::isAbsolutePath(clean);
}

bool command(const QString &cli, const QStringList &arguments, QByteArray &output) {
    if (cli.isEmpty()) return false;
    output.clear();
    QProcess process;
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#endif
    process.start(cli, arguments);
    const bool validating = arguments.first() == "validate-pack";
    if (!process.waitForStarted(3000) || !process.waitForFinished(validating ? 120000 : 15000)) {
        if (process.error() == QProcess::Timedout) output = "timeout";
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    output = process.readAllStandardOutput();
    if (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0) return true;
    output = process.readAllStandardError();
    return false;
}
} // namespace

PackReview PackImport::run(const QString &cli, Action action, const QString &source,
                           const PackReview &previous) {
    auto fail = [](const QString &message) {
        PackReview result;
        result.error = message;
        return result;
    };
    QByteArray output;
    if (!command(cli, {"paths", "--json"}, output))
        return fail(tr("Could not find your pack folder. Check the Klicky CLI and try again."));
    const auto paths = QJsonDocument::fromJson(output).object();
    PackReview result;
    result.folder = QDir::fromNativeSeparators(paths["user_sounds_dir"].toString());
    if (paths["schema_version"].toInt() != 1 || !localPath(result.folder)
        || QFileInfo(result.folder).fileName() != "sounds"
        || !paths["bundled_sounds_dirs"].isArray() || !paths["package_private_root"].isNull())
        return fail(tr("This installation needs manual folder setup. See the pack guide."));
    const QFileInfo folder(result.folder);
    if (linked(folder) || linked(QFileInfo(folder.absolutePath())))
        return fail(tr("Use a local pack folder without links."));
    if (action == Open) {
        if (!folder.isDir()) return fail(tr("Add a pack first to create your pack folder."));
        return result;
    }

    const QFileInfo input(source);
    result.source = source;
    result.name = input.fileName();
    if (!localPath(source) || linked(input) || !input.isDir() || !input.isReadable()
        || result.name.isEmpty() || result.name.startsWith('.') || result.name.startsWith('-')
        || result.name.trimmed() != result.name || result.name.endsWith('.'))
        return fail(tr("Choose a readable local folder with a plain pack name."));
    for (const QChar ch : result.name) {
        if (ch.category() == QChar::Other_Control || ch.category() == QChar::Other_Format
            || QStringLiteral("<>:\"/\\|?*").contains(ch))
            return fail(tr("Rename the pack folder to remove special characters."));
    }

    auto roots = paths["bundled_sounds_dirs"].toArray();
    roots.append(result.folder);
    // Configured search roots may be relative or network paths. Only inspect
    // them for conflicts. Source and destination still require local paths.
    auto conflict = [&]() -> QString {
#ifdef Q_OS_WIN
        // The engine refuses to enumerate more than 512 distinct packs. A duplicate
        // also has to match its ordinal comparison on case-sensitive Windows folders.
        if (!command(cli, {"list"}, output))
            return tr("Could not check the installed packs. Refresh the library and try again.");
        const auto names = QString::fromUtf8(output).split('\n', Qt::SkipEmptyParts);
        if (names.size() >= 512)
            return tr("The Windows library is full. Remove a pack before adding another.");
        for (auto name : names) {
            if (name.endsWith('\r')) name.chop(1);
            const int order = CompareStringOrdinal(reinterpret_cast<LPCWCH>(name.utf16()), name.size(),
                reinterpret_cast<LPCWCH>(result.name.utf16()), result.name.size(), TRUE);
            if (!order || order == CSTR_EQUAL)
                return tr("A pack already uses that name. Rename your copy and try again.");
        }
#endif
        for (const auto &root : std::as_const(roots)) {
            if (root.toString().isEmpty()) return tr("Check the configured sound folders.");
            const QFileInfo location(root.toString());
            if (location.exists() && (!location.isDir() || !location.isReadable()))
                return tr("Could not check an existing sound folder. Check read access.");
            const QFileInfo target(QDir(root.toString()).filePath(result.name));
            if (target.exists() || linked(target))
                return tr("A pack already uses that name. Rename your copy and try again.");
        }

        return {};
    };
    if (const auto error = conflict(); !error.isEmpty()) return fail(error);

    // Keep incomplete folders out of discovery. Only confirmation creates the user root.
    const bool adding = action == Add;
    if (adding && (previous.folder != result.folder || previous.source != source
                   || previous.files.isEmpty()))
        return fail(tr("The destination changed. Choose the pack again."));
    if (adding && !QDir().mkpath(folder.absolutePath()))
        return fail(tr("Could not create the parent folder. Check write access."));
    const auto parent = adding ? folder.absolutePath() : QDir::tempPath();
    for (const auto &root : std::as_const(roots)) {
        const QFileInfo location(root.toString());
        if (!location.exists()) continue;
        std::error_code ec;
        if (std::filesystem::equivalent(location.filesystemFilePath(),
                                        QFileInfo(parent).filesystemFilePath(), ec) || ec)
            return fail(tr("The staging folder overlaps a sound library. Check the sound paths."));
    }
    QTemporaryDir staging(parent + "/.klicky-import-XXXXXX");
    if (!staging.isValid()) return fail(tr("Could not stage the pack. Check free space and access."));

    // Preserve flat companion files such as licenses. Refuse a partial import.
    constexpr qint64 MiB = 1024 * 1024;
    qint64 extra = 4 * MiB;
    QDirIterator files(source, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    while (files.hasNext()) {
        const auto entry = files.nextFileInfo();
        const QString name = entry.fileName();
        std::error_code ec;
        if (linked(entry) || !entry.isFile() || result.files.size() >= 64
            || std::filesystem::hard_link_count(entry.filesystemFilePath(), ec) != 1 || ec)
            return fail(tr("Choose a folder with at most 64 regular files, no links or subfolders."));
        const bool config = name == "config.json", sound = name == "sound.ogg";
        const auto limit = config ? MiB : sound ? 32 * MiB : extra;
        QFile in(entry.absoluteFilePath()), out(staging.filePath(name));
        if (!in.open(QIODevice::ReadOnly)) return fail(tr("A pack file could not be read."));
        const auto bytes = in.read(limit + 1);
        if (bytes.size() > limit)
            return fail(tr("Use up to 1 MiB of JSON, 32 MiB of audio and 4 MiB of companion files."));
        if (in.error() != QFile::NoError || bytes.size() != entry.size() || !in.atEnd())
            return fail(tr("A pack file changed or could not be read. Choose the folder again."));
        if (!config && !sound) extra -= bytes.size();
        if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)
            || out.write(bytes) != bytes.size() || !out.flush())
            return fail(tr("Copy failed. Check free space and folder permissions."));
        result.files.insert(name, QCryptographicHash::hash(bytes, QCryptographicHash::Sha256));
    }
    if (!result.files.contains("config.json") || !result.files.contains("sound.ogg"))
        return fail(tr("Choose the folder containing both config.json and sound.ogg."));
    if (adding && result.files != previous.files)
        return fail(tr("The pack changed after review. Choose the folder again."));
    if (!command(cli, {"validate-pack", staging.path()}, output)
        || !output.startsWith("Sound pack is valid:")) {
        if (output == "timeout") return fail(tr("Validation timed out. Try the CLI on a local copy."));
        // Do not echo decoder output, paths or user-supplied key names in the window.
        if (output.contains("config.json"))
            return fail(tr("Check config.json for valid JSON and key definitions."));
        if (output.contains("sample") || output.contains("keys"))
            return fail(tr("Check that each key maps to a nonempty part of the recording."));
        if (output.contains("sound.ogg"))
            return fail(tr("Check sound.ogg. Try a fresh Ogg Vorbis export from the original recording."));
        return fail(tr("Could not validate the pack. Run klicky validate-pack on the folder for details."));
    }
    if (adding) {
        // Serialize Home writers across the final count, name check and rename.
        QLockFile lock(parent + "/.klicky-import.lock");
        lock.setStaleLockTime(0);
        if (!lock.tryLock())
            return fail(tr("Could not lock the library. Check permissions or retry after other imports."));
        // Another installation could have completed while the validator ran.
        if (const auto error = conflict(); !error.isEmpty()) return fail(error);
        if (!QDir().mkpath(result.folder) || linked(QFileInfo(result.folder))
            || !publishFolder(staging.path(), QDir(result.folder).filePath(result.name)))
            return fail(tr("Could not add the pack. Check for a name conflict or a read-only folder."));
        staging.setAutoRemove(false);
    }
    return result;
}

PackImport::PackImport(const QString &cli) : cli(cli) {
    connect(&watcher, &QFutureWatcher<PackReview>::finished, this, [this] {
        const auto completed = std::exchange(action, Idle);
        const auto result = watcher.result();
        notice = result.error;
        if (completed == Open) {
            if (notice.isEmpty()) {
                notice = QDesktopServices::openUrl(QUrl::fromLocalFile(result.folder))
                    ? review.error : tr("Could not open the pack folder.");
            }
        } else {
            review = result;
            installed = completed == Add && notice.isEmpty();
        }
        if (notice.isEmpty() && installed) notice = tr("Playback and settings are unchanged.");
        else if (notice.isEmpty() && ready())
            notice = tr("Validation passed. Add all %1 files?").arg(review.files.size());
        emit changed();
    });
}

void PackImport::reset() {
    if (busy()) return;
    review = {};
    notice.clear();
    installed = false;
    emit changed();
}

void PackImport::check(const QUrl &url) {
    if (busy()) return;
    reset();
    start(Check, url.isLocalFile() ? url.toLocalFile() : QString());
}

void PackImport::add() {
    if (ready()) start(Add, review.source);
}

void PackImport::openFolder() {
    if (!busy()) start(Open);
}

void PackImport::start(Action next, const QString &source) {
    action = next;
    notice = next == Add ? tr("Checking and adding the pack…")
           : next == Open ? tr("Opening the pack folder…") : tr("Checking the folder…");
    watcher.setFuture(QtConcurrent::run(&PackImport::run, cli, next, source, review));
    emit changed();
}
