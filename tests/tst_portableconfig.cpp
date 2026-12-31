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
    void compiledPortableEnables();
    void legacyConfigMigrates();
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

void TestPortableConfig::compiledPortableEnables()
{
    QTemporaryDir dir;
    QVERIFY(PortableConfig::isPortableDirectory(dir.path(), true));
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
