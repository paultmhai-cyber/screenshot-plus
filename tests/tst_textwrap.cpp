// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: shared editor/commit text wrapping.

#include "utils/textwrap.h"

#include <QFont>
#include <QtTest>

class TestTextWrap : public QObject
{
    Q_OBJECT

private slots:
    void shortTextUnbounded();
    void longTextWrapsToWidthAndGrowsHeight();
    void longWordBreaks();
    void explicitNewlines();
};

void TestTextWrap::shortTextUnbounded()
{
    QFont font;
    font.setPointSize(12);
    const QSize size = TextWrap::layoutSize(font, QStringLiteral("Hi"), 0);
    QVERIFY(size.width() > 2 * TextWrap::kPadding);
    QVERIFY(size.height() > 2 * TextWrap::kPadding);
}

void TestTextWrap::longTextWrapsToWidthAndGrowsHeight()
{
    QFont font;
    font.setPointSize(12);
    const QString text =
      QStringLiteral("one two three four five six seven eight nine ten");
    const QSize unbounded = TextWrap::layoutSize(font, text, 0);
    const QSize wrapped = TextWrap::layoutSize(font, text, 120);
    QVERIFY(wrapped.width() <= 120);
    QVERIFY(wrapped.height() > unbounded.height());
}

void TestTextWrap::longWordBreaks()
{
    QFont font;
    font.setPointSize(12);
    const QSize wrapped =
      TextWrap::layoutSize(font, QString(80, QLatin1Char('x')), 100);
    QVERIFY(wrapped.width() <= 100);
    QVERIFY(wrapped.height() > TextWrap::layoutSize(font, "x", 100).height());
}

void TestTextWrap::explicitNewlines()
{
    QFont font;
    font.setPointSize(12);
    const QSize one = TextWrap::layoutSize(font, QStringLiteral("a"), 0);
    const QSize three =
      TextWrap::layoutSize(font, QStringLiteral("a\nb\nc"), 0);
    QVERIFY(three.height() > one.height() * 2);
}

QTEST_MAIN(TestTextWrap)
#include "tst_textwrap.moc"
