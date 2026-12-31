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
    return probe.open(QIODevice::WriteOnly);
}

bool isPortableDirectory(const QString& directoryPath, bool compiledPortable)
{
    const QString dir = cleanDirPath(directoryPath);
    if (!QFileInfo(dir).isDir()) {
        return false;
    }
    const bool marker = QFileInfo(dir + QStringLiteral("/portable.ini")).isFile();
    const QFileInfo configFile(dir + QStringLiteral("/screenshot-plus.ini"));
    if (!compiledPortable && !marker && !configFile.isFile()) {
        return false;
    }
    // An existing but read-only config file cannot be updated in place;
    // fall back to the per-user location rather than losing settings.
    if (configFile.isFile() && !configFile.isWritable()) {
        return false;
    }
    return directoryIsWritable(dir);
}

QString configFilePath(const QString& directoryPath, bool compiledPortable)
{
    const QString dir = cleanDirPath(directoryPath);
    if (!isPortableDirectory(dir, compiledPortable)) {
        return {};
    }
    const QString configPath = dir + QStringLiteral("/screenshot-plus.ini");
    if (!QFileInfo(configPath).isFile()) {
        // Previous portable builds stored flameshot.ini beside the exe.
        const QString legacyPath = dir + QStringLiteral("/flameshot.ini");
        if (QFileInfo(legacyPath).isFile()) {
            if (!QFile::copy(legacyPath, configPath)) {
                return legacyPath;
            }
            // Migrate once only: park the legacy file so deleting
            // screenshot-plus.ini later does not resurrect old settings.
            QFile::rename(legacyPath,
                          legacyPath + QStringLiteral(".migrated"));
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
