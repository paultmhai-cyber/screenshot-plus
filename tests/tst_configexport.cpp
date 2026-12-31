// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: exported config never carries uploadClientSecret.

#include "utils/configexport.h"

#include <QtTest>

class TestConfigExport : public QObject
{
    Q_OBJECT

private slots:
    void stripsEverySpacingAndCase();
    void keepsOtherLinesAndTrailingNewline();
    void noExtraBlankLinePerExport();
};

void TestConfigExport::stripsEverySpacingAndCase()
{
    const QString in = QStringLiteral(
      "[General]\n"
      "uploadClientSecret=abc\n"
      "  UploadClientSecret = def\n"
      "\tUPLOADCLIENTSECRET\t=\tghi\n"
      "uiLanguage=vi\n");
    const QString out = ConfigExport::stripUploadClientSecret(in);
    QVERIFY(!out.contains(QStringLiteral("ecret")));
    QVERIFY(out.contains(QStringLiteral("uiLanguage=vi")));
}

void TestConfigExport::keepsOtherLinesAndTrailingNewline()
{
    const QString in = QStringLiteral("[General]\nuiLanguage=vi\n");
    QCOMPARE(ConfigExport::stripUploadClientSecret(in), in);
    const QString noNewline = QStringLiteral("uiLanguage=vi");
    QCOMPARE(ConfigExport::stripUploadClientSecret(noNewline), noNewline);
}

void TestConfigExport::noExtraBlankLinePerExport()
{
    QString text = QStringLiteral("[General]\nuiLanguage=vi\n");
    for (int i = 0; i < 3; ++i) {
        text = ConfigExport::stripUploadClientSecret(text);
    }
    QCOMPARE(text, QStringLiteral("[General]\nuiLanguage=vi\n"));
}

QTEST_MAIN(TestConfigExport)
#include "tst_configexport.moc"
