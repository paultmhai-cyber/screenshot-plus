// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: portable-mode path handling (config travels with the exe).

#include "portableconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>

namespace {

QString cleanDirPath(const QString& path)
{
    return QDir::cleanPath(path);
}

bool pathsEqual(const QString& a, const QString& b)
{
#if defined(Q_OS_WIN)
    return QString::compare(cleanDirPath(a), cleanDirPath(b),
                            Qt::CaseInsensitive) == 0;
#else
    return cleanDirPath(a) == cleanDirPath(b);
#endif
}

// Copy legacy -> configPath atomically: write a temp file in the same
// directory, flush/close-check it, make it writable (a read-only
// legacy file must still migrate to a writable config), then rename
// over the (absent) destination. A failure midway leaves no
// truncated screenshot-plus.ini behind.
bool copyAtomically(const QString& from, const QString& to)
{
    QFile source(from);
    if (!source.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray contents = source.readAll();
    if (source.error() != QFile::NoError) {
        return false;
    }
    source.close();
    QTemporaryFile temp(to + QStringLiteral(".tmp-XXXXXX"));
    temp.setAutoRemove(false);
    if (!temp.open()) {
        return false;
    }
    const QString tempPath = temp.fileName();
    bool ok = temp.write(contents) == contents.size() && temp.flush();
    temp.close();
    ok = ok && temp.error() == QFile::NoError;
    if (ok) {
        ok = QFile::setPermissions(
          tempPath,
          QFileDevice::ReadOwner | QFileDevice::WriteOwner |
            QFileDevice::ReadUser | QFileDevice::WriteUser |
            QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
    if (ok && !QFile::rename(tempPath, to)) {
        ok = false;
    }
    if (!ok) {
        QFile::remove(tempPath);
    }
    return ok;
}

} // namespace

namespace PortableConfig {

bool directoryIsWritable(const QString& directoryPath)
{
    const QString dir = cleanDirPath(directoryPath);
    if (!QFileInfo(dir).isDir()) {
        return false;
    }
    // Probe with a real file: permission bits alone lie on Windows ACLs
    // and read-only removable media.
    QTemporaryFile probe(
      dir + QStringLiteral("/.screenshot-plus-write-test-XXXXXX"));
    probe.setAutoRemove(true);
    return probe.open();
}

bool isPortableDirectory(const QString& directoryPath)
{
    const QString dir = cleanDirPath(directoryPath);
    if (!QFileInfo(dir).isDir()) {
        return false;
    }
    const bool marker = QFileInfo(dir + QStringLiteral("/portable.ini")).isFile();
    const QFileInfo configFile(dir + QStringLiteral("/screenshot-plus.ini"));
    // A lone legacy flameshot.ini beside the exe (previous portable
    // builds, marker deleted or never shipped) is itself the
    // portable signal: configFilePath() migrates it once. Without
    // this the settings silently fell back to AppData and the
    // legacy file was never migrated.
    const bool legacy =
      QFileInfo(dir + QStringLiteral("/flameshot.ini")).isFile();
    if (!marker && !configFile.isFile() && !legacy) {
        return false;
    }
    // An existing but read-only config file cannot be updated in place;
    // fall back to the per-user location rather than losing settings.
    if (configFile.isFile() && !configFile.isWritable()) {
        return false;
    }
    return directoryIsWritable(dir);
}

QString configFilePath(const QString& directoryPath)
{
    const QString dir = cleanDirPath(directoryPath);
    if (!isPortableDirectory(dir)) {
        return {};
    }
    const QString configPath = dir + QStringLiteral("/screenshot-plus.ini");
    if (!QFileInfo(configPath).isFile()) {
        // Previous portable builds stored flameshot.ini beside the exe.
        const QString legacyPath = dir + QStringLiteral("/flameshot.ini");
        if (QFileInfo(legacyPath).isFile()) {
            if (!copyAtomically(legacyPath, configPath)) {
                return legacyPath;
            }
            // Migrate once only: park the legacy file so deleting
            // screenshot-plus.ini later does not resurrect old settings.
            // QFile::rename() fails when the destination already exists
            // (an earlier migration), so walk to a free suffix instead
            // of silently leaving flameshot.ini in place to resurrect.
            bool parked = false;
            for (int suffix = 0; suffix < 100 && !parked; ++suffix) {
                const QString parkedPath =
                  legacyPath + QStringLiteral(".migrated") +
                  (suffix == 0
                     ? QString()
                     : QStringLiteral(".%1").arg(suffix));
                if (!QFileInfo::exists(parkedPath)) {
                    parked = QFile::rename(legacyPath, parkedPath);
                }
            }
            if (!parked && QFileInfo::exists(legacyPath)) {
                // Could not park it (locked/read-only): the copy beside
                // it would make the next run skip migration while the
                // legacy file still resurrects later. Drop the copy and
                // keep using the legacy file as the single source.
                // Check the removal: if it fails too, park the copy
                // aside under a non-config name instead, so no stale
                // screenshot-plus.ini is left to diverge from (or
                // resurrect after) the legacy file.
                if (!QFile::remove(configPath) &&
                    QFileInfo::exists(configPath)) {
                    bool copyParked = false;
                    for (int suffix = 0; suffix < 100 && !copyParked;
                         ++suffix) {
                        const QString parkedCopy =
                          configPath + QStringLiteral(".partial") +
                          (suffix == 0
                             ? QString()
                             : QStringLiteral(".%1").arg(suffix));
                        if (!QFileInfo::exists(parkedCopy)) {
                            copyParked =
                              QFile::rename(configPath, parkedCopy);
                        }
                    }
                    if (!copyParked) {
                        // Both files are stuck in place. Use the new
                        // config (the file future runs will pick) so
                        // settings are written to one place only,
                        // rather than diverging between the two.
                        return configPath;
                    }
                }
                return legacyPath;
            }
        }
    }
    return configPath;
}

QString resolveSavePath(const QString& storedPath,
                        const QString& applicationDirectory,
                        const QString& fallbackPath)
{
    const QString stored = storedPath.trimmed();
    if (!stored.isEmpty()) {
        const QString candidate =
          QFileInfo(stored).isRelative()
            ? cleanDirPath(QDir(applicationDirectory).filePath(stored))
            : cleanDirPath(stored);
        if (QFileInfo(candidate).isDir()) {
            return candidate;
        }
    }
    return cleanDirPath(fallbackPath);
}

QString storableSavePath(const QString& savePath,
                         const QString& applicationDirectory,
                         const QString& defaultSavePath,
                         bool portableMode)
{
    const QString trimmed = savePath.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QString appDir = cleanDirPath(applicationDirectory);
    const QString absolute =
      QFileInfo(trimmed).isRelative()
        ? cleanDirPath(QDir(appDir).filePath(trimmed))
        : cleanDirPath(trimmed);

    if (!portableMode) {
        return absolute;
    }
    // The default save folder is per machine: store nothing and let each
    // PC derive its own Pictures folder.
    if (!defaultSavePath.isEmpty() && pathsEqual(absolute, defaultSavePath)) {
        return {};
    }
    // A folder inside the portable tree travels with it: store it
    // relative so drive-letter changes do not break it.
    const QString relative = QDir(appDir).relativeFilePath(absolute);
    if (QFileInfo(relative).isRelative() && relative != QStringLiteral("..") &&
        !relative.startsWith(QStringLiteral("../"))) {
        return relative;
    }
    // Explicit folder outside the portable tree: keep it absolute.
    // resolveSavePath() falls back on machines where it does not exist.
    return absolute;
}

} // namespace PortableConfig
