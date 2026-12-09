// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Rows of trait badges in stat blocks. Font-independent checks, with every
// badge the same trait so each one is as wide as the next:
//   - a row that fits keeps its badges at their natural width;
//   - beside a sidebar, adding badges one by one, the row is squeezed
//     (narrower badges, still one line) before it ever wraps;
//   - a row that wraps does so between whole badges: every line starts at
//     the row's left edge (the end caps go with the first and last badge,
//     so a cap is never alone on a line);
//   - copied (and searched) text is the traits in capitals, one word each;
//   - each kind of trait has its theme's colour, and only the first and
//     last badges carry the end caps;
//   - TraitRow on its own, in a plain document: build() makes a row of
//     badges from the parser's line, and fit() squeezes it and gives the
//     badges back.

#include "RenderTestHelpers.h"

#include "Rendering/TraitRow.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QTextBlock>
#include <QTextLayout>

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
    void rowText();
    void badgeColours_data();
    void badgeColours();
    void endCapsOnFirstAndLast();
    void singleBadge();
    void squeezedBeforeWrapping();
    void wrapsBetweenWholeBadges();
    void buildOnItsOwn();
    void fitOnItsOwn();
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

namespace
{
    // A row of mixed traits: uncommon, size, a plain one twice, alignment,
    // rare, unique (each kind takes its own colour).
    const QString kMixed = QStringLiteral(
        "item(\n# Thing\n## Creature 1\n-\n;Uncommon,Large,Dragon,Dragon,NE,Rare,Unique,Fire\n"
        "**Perception** +1\n)\n");
    const QStringList kMixedNames{"UNCOMMON", "LARGE", "DRAGON", "DRAGON", "NE", "RARE", "UNIQUE", "FIRE"};
    constexpr qreal kScale = 4; // pixels per point

    // Each badge's left edge and line, in row order.
    std::vector<rendertest::Spot> spots(const scribe::PageLayout &l)
    {
        std::vector<rendertest::Spot> out;
        for (const QString &name : kMixedNames)
        {
            for (const rendertest::Spot &s : rendertest::find(l, name + QLatin1Char(' ')))
            {
                const bool seen = std::any_of(out.begin(), out.end(), [&](const rendertest::Spot &o) {
                    return qAbs(o.rect.left() - s.rect.left()) < 0.01;
                });
                if (!seen)
                {
                    out.push_back(s);
                    break;
                }
            }
        }
        std::sort(out.begin(), out.end(), [](const rendertest::Spot &a, const rendertest::Spot &b) {
            return a.rect.left() < b.rect.left();
        });
        return out;
    }

    // The colour `dx` points right of `spot`'s left edge, at the badge's
    // middle height.
    QColor colourAt(const QImage &page, const rendertest::Spot &spot, qreal dx)
    {
        return page.pixelColor(QPointF((spot.rect.left() + dx) * kScale,
                                       spot.rect.center().y() * kScale).toPoint());
    }

    bool close(const QColor &a, const QColor &b)
    {
        return qAbs(a.red() - b.red()) <= 3 && qAbs(a.green() - b.green()) <= 3 &&
               qAbs(a.blue() - b.blue()) <= 3;
    }
} // namespace

void TraitRowTests::rowText()
{
    const auto l = rendertest::layout(kMixed);
    const QString text = l->plainText().text;
    QVERIFY2(text.contains(kMixedNames.join(QLatin1Char(' ')) + QLatin1Char(' ')), qPrintable(text));
}

void TraitRowTests::badgeColours_data()
{
    QTest::addColumn<QString>("theme");
    for (const scribe::Theme::Preset &preset : scribe::Theme::presets())
    {
        QTest::newRow(preset.key) << QString::fromLatin1(preset.key);
    }
}

void TraitRowTests::badgeColours()
{
    QFETCH(QString, theme);
    const scribe::Theme t = scribe::Theme::preset(theme);
    const auto l = rendertest::layout(kMixed, theme);
    const auto row = spots(*l);
    QCOMPARE(static_cast<int>(row.size()), static_cast<int>(kMixedNames.size()));
    const QImage page = rendertest::paint(*l, row.front().page, kScale);
    // In the padding left of each badge's text, past its border; the first
    // badge also has the end cap before it.
    const qreal border = 0.1 * scribe::kRem;
    const qreal cap = 2.25;
    for (size_t i = 0; i < row.size(); ++i)
    {
        const QString name = kMixedNames[static_cast<qsizetype>(i)];
        const qreal dx = (i == 0 ? cap : 0) + border + 1.5;
        const QColor got = colourAt(page, row[i], dx);
        // By kind, from the theme's colours (not traitColor(), which is
        // what's being checked).
        const QColor want = name == QStringLiteral("UNCOMMON") ? t.traitUncommon
                            : name == QStringLiteral("RARE")   ? t.traitRare
                            : name == QStringLiteral("UNIQUE") ? t.traitUnique
                            : name == QStringLiteral("LARGE")  ? t.traitSize
                            : name == QStringLiteral("NE")     ? t.traitAlignment
                                                               : t.traitFill;
        QVERIFY2(close(got, want), qPrintable(QStringLiteral("%1: %2, want %3")
                                                  .arg(name, got.name(), want.name())));
    }
}

void TraitRowTests::endCapsOnFirstAndLast()
{
    const scribe::Theme t = scribe::Theme::pathfinder();
    const auto l = rendertest::layout(kMixed);
    const auto row = spots(*l);
    QCOMPARE(static_cast<int>(row.size()), static_cast<int>(kMixedNames.size()));
    const QImage page = rendertest::paint(*l, row.front().page, kScale);
    // 2 pt in: inside the first badge's cap (cap 2.25 pt + border), but past
    // a middle badge's border (1 pt) into its fill.
    QVERIFY(close(colourAt(page, row.front(), 2), t.traitBorder));
    for (size_t i = 1; i < row.size(); ++i)
    {
        QVERIFY2(!close(colourAt(page, row[i], 2), t.traitBorder),
                 qPrintable(kMixedNames[static_cast<qsizetype>(i)]));
    }
    // The last badge ends with a cap: walk right from its start to the
    // page background; the 1.5 pt just before that is the cap.
    const rendertest::Spot &last = row.back();
    const qreal middle = last.rect.center().y() * kScale;
    qreal right = last.rect.left();
    while (right < l->spec().width &&
           !close(page.pixelColor(QPointF(right * kScale, middle).toPoint()), t.pageBg))
    {
        right += 0.25;
    }
    QVERIFY(close(page.pixelColor(QPointF((right - 1.5) * kScale, middle).toPoint()), t.traitBorder));
}

// The parser's line in a document of its own, between two paragraphs.
namespace
{
    std::unique_ptr<QTextDocument> rowDocument(const QStringList &names)
    {
        auto doc = std::make_unique<QTextDocument>();
        doc->setMarkdown(QStringLiteral("Before\n\n") + scribe::TraitRow::line(names) +
                         QStringLiteral("\n\nAfter\n"));
        scribe::TraitRow::build(*doc, scribe::Theme::pathfinder());
        return doc;
    }
} // namespace

void TraitRowTests::buildOnItsOwn()
{
    const auto doc = rowDocument({QStringLiteral("Rare"), QStringLiteral("small"),
                                  QStringLiteral("Fire")});
    const QTextBlock before = doc->begin();
    const QTextBlock row = before.next();
    QCOMPARE(before.text(), QStringLiteral("Before"));
    QVERIFY(!scribe::TraitRow::isRow(before));
    QVERIFY(scribe::TraitRow::isRow(row));
    QVERIFY(!scribe::TraitRow::isRow(row.next()));
    QCOMPARE(row.next().text(), QStringLiteral("After"));

    // One badge per name, in capitals; nothing else in the row.
    QStringList words;
    for (auto it = row.begin(); !it.atEnd(); ++it)
    {
        const QTextCharFormat format = it.fragment().charFormat();
        QVERIFY(scribe::TraitRow::isBadge(format));
        for (int i = 0; i < it.fragment().length(); ++i)
        {
            words << scribe::TraitRow::word(format);
        }
    }
    QCOMPARE(words, (QStringList{QStringLiteral("RARE"), QStringLiteral("SMALL"),
                                 QStringLiteral("FIRE")}));
    const QTextCharFormat plain = before.begin().fragment().charFormat();
    QVERIFY(!scribe::TraitRow::isBadge(plain));
    QVERIFY(scribe::TraitRow::word(plain).isEmpty());
    QVERIFY(scribe::TraitRow::height() > 0);
}

void TraitRowTests::fitOnItsOwn()
{
    const auto doc = rowDocument({QStringLiteral("Alpha"), QStringLiteral("Alpha"),
                                  QStringLiteral("Alpha"), QStringLiteral("Alpha")});
    doc->setTextWidth(2000);
    doc->documentLayout()->frameBoundingRect(doc->rootFrame());
    const QTextBlock row = doc->begin().next();
    auto rowWidth = [&] {
        doc->markContentsDirty(row.position(), row.length());
        doc->documentLayout()->frameBoundingRect(doc->rootFrame());
        return row.layout()->lineAt(0).naturalTextWidth();
    };
    const qreal natural = rowWidth();
    QVERIFY(natural > 0);

    // Room enough: nothing to do.
    QVERIFY(!scribe::TraitRow::fit(row, natural + 10));
    // A little short: squeezed to fit.
    QVERIFY(scribe::TraitRow::fit(row, natural - 10));
    const qreal squeezed = rowWidth();
    QVERIFY2(squeezed <= natural - 10 && squeezed > natural - 20,
             qPrintable(QStringLiteral("%1 from %2").arg(squeezed).arg(natural)));
    // At most half the space beside each badge's text goes (0.5rem either
    // side, 4 badges; a plain document has no paint device, so a layout
    // unit is a point). Just within that is squeezed; just past it isn't.
    const qreal mostSqueeze = 4 * 2 * (0.5 * scribe::kRem / 2);
    QVERIFY(scribe::TraitRow::fit(row, natural - mostSqueeze + 2));
    QVERIFY(rowWidth() <= natural - mostSqueeze + 2);
    QVERIFY(scribe::TraitRow::fit(row, natural - mostSqueeze - 1));
    QCOMPARE(rowWidth(), natural);
    // Far too short: left as made, to wrap between badges.
    QVERIFY(scribe::TraitRow::fit(row, natural - 10));
    QVERIFY(scribe::TraitRow::fit(row, natural / 2));
    QCOMPARE(rowWidth(), natural);
    QVERIFY(!scribe::TraitRow::fit(row, natural / 2));
    // Squeezed, then room again: the badges come back as made.
    QVERIFY(scribe::TraitRow::fit(row, natural - 10));
    QVERIFY(scribe::TraitRow::fit(row, natural + 10));
    QCOMPARE(rowWidth(), natural);
}

RENDER_TEST_MAIN(TraitRowTests)
#include "TraitRowTests.moc"
