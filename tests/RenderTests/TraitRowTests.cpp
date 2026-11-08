// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Rows of trait badges in stat blocks. Font-independent checks, with every
// badge the same trait so each one is as wide as the next:
//   - a row that fits keeps its badges at their natural width;
//   - beside a sidebar, adding badges one by one, the row is squeezed
//     (narrower badges, still one line) before it ever wraps;
//   - a row that wraps does so between whole badges: every line starts at
//     the row's left edge (the end caps go with the first and last badge,
//     so a cap is never alone on a line).

#include "RenderTestHelpers.h"

#include <QApplication>

namespace
{
    QString statBlock(int traits, bool besideSidebar)
    {
        QString md;
        if (besideSidebar)
        {
            md += QStringLiteral("right(\n# Side\nA sidebar beside the stat block, narrowing its lines.\n)\n");
        }
        QStringList names;
        for (int i = 0; i < traits; ++i)
        {
            names << QStringLiteral("Alpha");
        }
        md += QStringLiteral("item(\n# Thing\n## Creature 1\n-\n;") + names.join(QLatin1Char(','))
              + QStringLiteral("\n**Perception** +1\n)\n");
        return md;
    }

    // Left edges and tops of the row's badges, in order.
    std::vector<rendertest::Spot> badges(int traits, bool besideSidebar)
    {
        const auto l = rendertest::layout(statBlock(traits, besideSidebar));
        return rendertest::find(*l, QStringLiteral("ALPHA "));
    }

    bool wrapped(const std::vector<rendertest::Spot> &row)
    {
        return row.back().rect.top() > row.front().rect.top() + 1;
    }
    // The second badge's width: the first one carries the left end cap.
    qreal width(const std::vector<rendertest::Spot> &row)
    {
        return row.at(2).rect.left() - row.at(1).rect.left();
    }
} // namespace

class TraitRowTests : public QObject
{
    Q_OBJECT

    private slots:
    void singleBadge();
    void squeezedBeforeWrapping();
    void wrapsBetweenWholeBadges();
};

void TraitRowTests::singleBadge()
{
    const auto row = badges(1, false);
    QCOMPARE(static_cast<int>(row.size()), 1);
}

void TraitRowTests::squeezedBeforeWrapping()
{
    // A badge's natural width: a short row at full width.
    const qreal natural = width(badges(4, false));
    QVERIFY(natural > 5);

    int firstSqueezed = -1;
    int firstWrapped = -1;
    for (int k = 3; k <= 40 && firstWrapped < 0; ++k)
    {
        const auto row = badges(k, true);
        QCOMPARE(static_cast<int>(row.size()), k);
        if (wrapped(row))
        {
            firstWrapped = k;
        }
        else if (width(row) < natural - 0.25)
        {
            if (firstSqueezed < 0)
            {
                firstSqueezed = k;
            }
        }
        else
        {
            // Not squeezed: only while the row fits as it is.
            QVERIFY2(firstSqueezed < 0,
                     qPrintable(QStringLiteral("%1 badges back at natural width after squeezing").arg(k)));
            QVERIFY2(qAbs(width(row) - natural) < 0.25,
                     qPrintable(QStringLiteral("%1 badges: width %2, natural %3")
                                    .arg(k).arg(width(row)).arg(natural)));
        }
    }
    QVERIFY2(firstWrapped > 0, "the row never wrapped beside the sidebar");
    QVERIFY2(firstSqueezed > 0 && firstSqueezed < firstWrapped,
             qPrintable(QStringLiteral("squeezed first at %1 badges, wrapped at %2")
                            .arg(firstSqueezed).arg(firstWrapped)));
}

void TraitRowTests::wrapsBetweenWholeBadges()
{
    for (const bool sidebar : {false, true})
    {
        const auto row = badges(40, sidebar);
        QVERIFY2(wrapped(row), "40 badges should need more than one line");
        const qreal left = row.front().rect.left();
        qreal lineTop = row.front().rect.top();
        int lines = 1;
        for (const rendertest::Spot &badge : row)
        {
            if (badge.rect.top() > lineTop + 1)
            {
                ++lines;
                lineTop = badge.rect.top();
                QVERIFY2(qAbs(badge.rect.left() - left) < 0.5,
                         qPrintable(QStringLiteral("line %1 starts at %2, the row at %3")
                                        .arg(lines).arg(badge.rect.left()).arg(left)));
            }
        }
        QVERIFY(lines >= 2);
    }
}

RENDER_TEST_MAIN(TraitRowTests)
#include "TraitRowTests.moc"
