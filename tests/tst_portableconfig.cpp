// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: portable config path logic.

#include "utils/portableconfig.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestPortableConfig : public QObject
{
    Q_OBJECT

private slots:
    void noMarkerNotPortable();
    void markerEnablesPortable();
    void existingConfigEnablesPortable();
    void deletingMarkerAndConfigOptsOut();
    void legacyRenameDestinationTaken();
    void legacyConfigMigrates();
    void legacyOnlyIsPortableAndMigrates();
    void readOnlyLegacyMigratesToWritableConfig();
    void savePathInsideTreeStoredRelative();
    void savePathDefaultStoredEmpty();
    void savePathOutsideKeptAbsoluteAndFallsBack();
    void savePathRelativeResolvesAgainstExeDir();
};

static bool touch(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly);
}

void TestPortableConfig::noMarkerNotPortable()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(!PortableConfig::isPortableDirectory(dir.path()));
    QVERIFY(PortableConfig::configFilePath(dir.path()).isEmpty());
}

void TestPortableConfig::markerEnablesPortable()
{
    QTemporaryDir dir;
    QVERIFY(touch(dir.filePath(QStringLiteral("portable.ini"))));
    QVERIFY(PortableConfig::isPortableDirectory(dir.path()));
    QCOMPARE(PortableConfig::configFilePath(dir.path()),
             QDir::cleanPath(dir.path()) +
               QStringLiteral("/screenshot-plus.ini"));
}

void TestPortableConfig::existingConfigEnablesPortable()
{
    QTemporaryDir dir;
    QVERIFY(touch(dir.filePath(QStringLiteral("screenshot-plus.ini"))));
    QVERIFY(PortableConfig::isPortableDirectory(dir.path()));
}

// The portable build ships portable.ini; deleting it (and the config)
// must opt back into per-user settings, as the marker/README promise.
// There is no compiled-in forcing: no marker + no config = not portable.
void TestPortableConfig::deletingMarkerAndConfigOptsOut()
{
    QTemporaryDir dir;
    QVERIFY(touch(dir.filePath(QStringLiteral("portable.ini"))));
    QVERIFY(PortableConfig::isPortableDirectory(dir.path()));
    QVERIFY(QFile::remove(dir.filePath(QStringLiteral("portable.ini"))));
    QVERIFY(!PortableConfig::isPortableDirectory(dir.path()));
    QVERIFY(PortableConfig::configFilePath(dir.path()).isEmpty());
}

void TestPortableConfig::legacyConfigMigrates()
{
    QTemporaryDir dir;
    QVERIFY(touch(dir.filePath(QStringLiteral("portable.ini"))));
    QFile legacy(dir.filePath(QStringLiteral("flameshot.ini")));
    QVERIFY(legacy.open(QIODevice::WriteOnly));
    legacy.write("[General]\nuiLanguage=vi\n");
    legacy.close();

    const QString path = PortableConfig::configFilePath(dir.path());
    QVERIFY(path.endsWith(QStringLiteral("/screenshot-plus.ini")));
    QFile migrated(path);
    QVERIFY(migrated.open(QIODevice::ReadOnly));
    QVERIFY(migrated.readAll().contains("uiLanguage=vi"));
}

// Only flameshot.ini beside the exe (no marker, no new config):
// still portable, and the legacy settings migrate.
void TestPortableConfig::legacyOnlyIsPortableAndMigrates()
{
    QTemporaryDir dir;
    QFile legacy(dir.filePath(QStringLiteral("flameshot.ini")));
    QVERIFY(legacy.open(QIODevice::WriteOnly));
    legacy.write("[General]\nuiLanguage=vi\n");
    legacy.close();

    QVERIFY(PortableConfig::isPortableDirectory(dir.path()));
    const QString path = PortableConfig::configFilePath(dir.path());
    QVERIFY(path.endsWith(QStringLiteral("/screenshot-plus.ini")));
    QFile migrated(path);
    QVERIFY(migrated.open(QIODevice::ReadOnly));
    QVERIFY(migrated.readAll().contains("uiLanguage=vi"));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("flameshot.ini"))));
}

// An earlier flameshot.ini.migrated must not make the rename fail and
// leave flameshot.ini behind to resurrect after the new config is
// deleted.
void TestPortableConfig::legacyRenameDestinationTaken()
{
    QTemporaryDir dir;
    QVERIFY(touch(dir.filePath(QStringLiteral("portable.ini"))));
    QFile parked(dir.filePath(QStringLiteral("flameshot.ini.migrated")));
    QVERIFY(parked.open(QIODevice::WriteOnly));
    parked.write("old-parked\n");
    parked.close();
    QFile legacy(dir.filePath(QStringLiteral("flameshot.ini")));
    QVERIFY(legacy.open(QIODevice::WriteOnly));
    legacy.write("[General]\nuiLanguage=vi\n");
    legacy.close();

    const QString path = PortableConfig::configFilePath(dir.path());
    QVERIFY(path.endsWith(QStringLiteral("/screenshot-plus.ini")));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("flameshot.ini"))));
    // The earlier parked file is untouched.
    QFile parkedAgain(dir.filePath(QStringLiteral("flameshot.ini.migrated")));
    QVERIFY(parkedAgain.open(QIODevice::ReadOnly));
    QCOMPARE(parkedAgain.readAll(), QByteArray("old-parked\n"));
    // Deleting the new config does not resurrect the legacy settings.
    QVERIFY(QFile::remove(path));
    QCOMPARE(PortableConfig::configFilePath(dir.path()), path);
    QVERIFY(!QFileInfo::exists(path));
}

void TestPortableConfig::readOnlyLegacyMigratesToWritableConfig()
{
    QTemporaryDir dir;
    QFile legacy(dir.filePath(QStringLiteral("flameshot.ini")));
    QVERIFY(legacy.open(QIODevice::WriteOnly));
    legacy.write("[General]\nuiLanguage=vi\n");
    legacy.close();
    QVERIFY(QFile::setPermissions(legacy.fileName(),
                                  QFileDevice::ReadOwner |
                                    QFileDevice::ReadUser));

    const QString path = PortableConfig::configFilePath(dir.path());
    QVERIFY(path.endsWith(QStringLiteral("/screenshot-plus.ini")));
    QVERIFY(QFileInfo(path).isWritable());
#if defined(Q_OS_UNIX)
    // Portable config is 0644, never the temp file's 0600: the next
    // machine/account must be able to read it.
    const auto permissions = QFileInfo(path).permissions();
    QVERIFY(permissions & QFileDevice::ReadGroup);
    QVERIFY(permissions & QFileDevice::ReadOther);
    QVERIFY(!(permissions & QFileDevice::WriteGroup));
    QVERIFY(!(permissions & QFileDevice::WriteOther));
#endif
    QFile migrated(path);
    QVERIFY(migrated.open(QIODevice::ReadOnly));
    QCOMPARE(migrated.readAll(), QByteArray("[General]\nuiLanguage=vi\n"));
    // No temp file left behind by the atomic copy.
    QCOMPARE(QDir(dir.path()).entryList({ QStringLiteral("*.tmp-*") },
                                        QDir::Files),
             QStringList());
}

void TestPortableConfig::savePathInsideTreeStoredRelative()
{
    QTemporaryDir dir;
    const QString shots = dir.filePath(QStringLiteral("Screenshots"));
    QVERIFY(QDir().mkpath(shots));
    const QString stored = PortableConfig::storableSavePath(
      shots, dir.path(), QStringLiteral("/home/user/Pictures"), true);
    QCOMPARE(stored, QStringLiteral("Screenshots"));
    QCOMPARE(PortableConfig::resolveSavePath(
               stored, dir.path(), QStringLiteral("/home/user/Pictures")),
             QDir::cleanPath(shots));
}

void TestPortableConfig::savePathDefaultStoredEmpty()
{
    QTemporaryDir dir;
    QTemporaryDir pictures;
    const QString stored = PortableConfig::storableSavePath(
      pictures.path(), dir.path(), pictures.path(), true);
    QVERIFY(stored.isEmpty());
    // Empty resolves to this machine's Pictures folder.
    QCOMPARE(PortableConfig::resolveSavePath(QString(), dir.path(),
                                             pictures.path()),
             QDir::cleanPath(pictures.path()));
}

void TestPortableConfig::savePathOutsideKeptAbsoluteAndFallsBack()
{
    QTemporaryDir dir;
    QTemporaryDir outside;
    const QString stored = PortableConfig::storableSavePath(
      outside.path(), dir.path(), QStringLiteral("/home/user/Pictures"),
      true);
    QCOMPARE(stored, QDir::cleanPath(outside.path()));
    // Same value on a machine where that folder does not exist.
    const QString missing = outside.path() + QStringLiteral("-gone");
    QCOMPARE(PortableConfig::resolveSavePath(
               missing, dir.path(), QStringLiteral("/home/user/Pictures")),
             QStringLiteral("/home/user/Pictures"));
}

void TestPortableConfig::savePathRelativeResolvesAgainstExeDir()
{
    QTemporaryDir dir;
    QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("Anh"))));
    QCOMPARE(PortableConfig::resolveSavePath(
               QStringLiteral("Anh"), dir.path(),
               QStringLiteral("/home/user/Pictures")),
             QDir::cleanPath(dir.filePath(QStringLiteral("Anh"))));
    // Relative folder that is not there falls back instead of erroring.
    QCOMPARE(PortableConfig::resolveSavePath(
               QStringLiteral("KhongCo"), dir.path(),
               QStringLiteral("/home/user/Pictures")),
             QStringLiteral("/home/user/Pictures"));
}

QTEST_MAIN(TestPortableConfig)
#include "tst_portableconfig.moc"
