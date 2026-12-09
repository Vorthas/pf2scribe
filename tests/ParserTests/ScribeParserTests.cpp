// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// scribe::parse() on its own: what a Scribe document turns into (sections,
// columns, blocks, directives, the contents) before anything is laid out.
// Pins down today's behaviour, so the renderer can be restructured against it.
// Shared renderer code: copy this file to pf2monster unchanged.

#include "Rendering/ScribeParser.h"
#include "Rendering/TraitRow.h"

#include <QtTest>

using namespace scribe;

namespace
{
    const QChar kBreak(QChar::LineSeparator); // a line break inside a paragraph
    const QChar kNbsp(0x00A0);

    // "a\nb" from a list of lines, to keep test documents readable.
    QString lines(std::initializer_list<const char *> list)
    {
        QStringList out;
        for (const char *line : list)
        {
            out << QString::fromUtf8(line);
        }
        return out.join(QLatin1Char('\n'));
    }

    // The only block of the only section's only column.
    const Block &onlyBlock(const Document &doc)
    {
        static const Block none;
        if (doc.sections.size() != 1 || doc.sections[0].columns.size() != 1 ||
            doc.sections[0].columns[0].blocks.size() != 1)
        {
            return none;
        }
        return doc.sections[0].columns[0].blocks[0];
    }

    // The markdown of the only block, without the contents tags.
    QString onlyMarkdown(const Document &doc)
    {
        return withoutTocTags(onlyBlock(doc).columns.value(0));
    }
} // namespace

class ScribeParserTests : public QObject
{
    Q_OBJECT

    private slots:
    void emptyDocument();
    void plainTextIsOneMarkdownBlock();
    void directives();
    void titleAndWatermarkAreOneLine();
    void slashEndsABand();
    void equalsStartsANewPage();
    void barStartsAColumn();
    void headIsItsOwnSection();
    void sidebars();
    void boxKinds_data();
    void boxKinds();
    void barInsideABoxSplitsIt();
    void blockNameCaseAndSpacing();
    void unknownBlockNameIsText();
    void unterminatedBlockWarns();
    void itemTraitLine();
    void traitLineOnlyInItems();
    void loneDashIsARule();
    void singleNewlinesAreLineBreaks();
    void tablesAndListsAreNotJoined();
    void indentedLineKeepsItsSpaces();
    void fencedCodeIsVerbatim();
    void comments();
    void percentHidesTheRest();
    void contentReferences();
    void contentReferenceErrors();
    void cssBracesAreNotReferences();
    void sticky();
    void windowsLineEndings();
    void contentsEntries();
    void contentsAnchorsInMarkdown();
    void contentsLinesSurviveComments();
    void withoutTocTagsRemovesBothKinds();
};

void ScribeParserTests::emptyDocument()
{
    const Document doc = parse(QString());
    QVERIFY(doc.sections.isEmpty());
    QVERIFY(doc.toc.isEmpty());
    QVERIFY(doc.warnings.isEmpty());
    QVERIFY(!doc.pageNumbers);
}

void ScribeParserTests::plainTextIsOneMarkdownBlock()
{
    const Document doc = parse(lines({"Hello", "", "World"}));
    QCOMPARE(doc.sections.size(), 1);
    QCOMPARE(doc.sections[0].kind, SectionKind::Normal);
    QVERIFY(!doc.sections[0].pageBreakBefore);
    QCOMPARE(onlyBlock(doc).kind, BlockKind::Markdown);
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("Hello\n\nWorld"));
}

void ScribeParserTests::directives()
{
    const Document doc = parse(lines({"pagenumbers", "reset", "Text", "fonts (",
                                      "  @import url(one);", "", "@import url(two);", ")"}));
    QVERIFY(doc.pageNumbers);
    QVERIFY(doc.reset);
    QCOMPARE(doc.fonts, (QStringList{QStringLiteral("@import url(one);"),
                                     QStringLiteral("@import url(two);")}));
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("Text")); // directives aren't text
}

void ScribeParserTests::titleAndWatermarkAreOneLine()
{
    const Document doc = parse(lines({"title (", "  The   Long", "Title ((Book))", ")",
                                      "watermark (", "Draft", "copy", ")"}));
    QCOMPARE(doc.title, QStringLiteral("The Long Title ((Book))"));
    QCOMPARE(doc.watermark, QStringLiteral("Draft copy"));
    QVERIFY(doc.toc.isEmpty()); // a title isn't a heading
    QVERIFY(doc.sections.isEmpty());
}

void ScribeParserTests::slashEndsABand()
{
    const Document doc = parse(lines({"one", "/", "two", "/", "/"}));
    QCOMPARE(doc.sections.size(), 2); // empty bands are dropped
    QCOMPARE(withoutTocTags(doc.sections[1].columns[0].blocks[0].columns[0]),
             QStringLiteral("two"));
    QVERIFY(!doc.sections[1].pageBreakBefore);
}

void ScribeParserTests::equalsStartsANewPage()
{
    const Document doc = parse(lines({"one", "=", "=", "two"}));
    QCOMPARE(doc.sections.size(), 2);
    QVERIFY(!doc.sections[0].pageBreakBefore);
    QVERIFY(doc.sections[1].pageBreakBefore);
}

void ScribeParserTests::barStartsAColumn()
{
    const Document doc = parse(lines({"left text", "|", "middle", "|", "right text"}));
    QCOMPARE(doc.sections.size(), 1);
    const QList<Column> &columns = doc.sections[0].columns;
    QCOMPARE(columns.size(), 3);
    QCOMPARE(columns[0].blocks[0].columns[0], QStringLiteral("left text"));
    QCOMPARE(columns[2].blocks[0].columns[0], QStringLiteral("right text"));
}

void ScribeParserTests::headIsItsOwnSection()
{
    const Document doc = parse(lines({"before", "head (", "# Big Title", "Intro", ")", "after"}));
    QCOMPARE(doc.sections.size(), 3);
    QCOMPARE(doc.sections[1].kind, SectionKind::Head);
    QCOMPARE(doc.sections[1].columns[0].blocks[0].kind, BlockKind::Markdown);
    QCOMPARE(doc.sections[1].columns[0].blocks[0].columns[0],
             QStringLiteral("# Big Title\nIntro"));
    QCOMPARE(doc.sections[2].kind, SectionKind::Normal);
}

void ScribeParserTests::sidebars()
{
    for (const auto &[name, sectionKind, blockKind] :
         {std::tuple{"left", SectionKind::Left, BlockKind::SidebarLeft},
          std::tuple{"right", SectionKind::Right, BlockKind::SidebarRight}})
    {
        // "left" alone is just text.
        QCOMPARE(onlyBlock(parse(QString::fromLatin1(name))).kind, BlockKind::Markdown);
        const Document real = parse(QString::fromLatin1(name) + QStringLiteral("(\nSide\n)\nMain\n/\nAfter"));
        QCOMPARE(real.sections.size(), 2);
        const Section &s = real.sections[0];
        QCOMPARE(s.kind, sectionKind);
        QCOMPARE(s.columns.size(), 2); // [0] the sidebar, [1] the main text
        QCOMPARE(s.columns[0].blocks[0].kind, blockKind);
        QCOMPARE(s.columns[0].blocks[0].columns[0], QStringLiteral("Side"));
        QCOMPARE(s.columns[1].blocks[0].columns[0], QStringLiteral("Main"));
        QCOMPARE(real.sections[1].kind, SectionKind::Normal);
    }
}

void ScribeParserTests::boxKinds_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<BlockKind>("kind");
    QTest::newRow("info") << QStringLiteral("info") << BlockKind::Info;
    QTest::newRow("rules") << QStringLiteral("rules") << BlockKind::Rules;
    QTest::newRow("sample") << QStringLiteral("sample") << BlockKind::Sample;
    QTest::newRow("note") << QStringLiteral("note") << BlockKind::Note;
    QTest::newRow("math") << QStringLiteral("math") << BlockKind::Math;
    QTest::newRow("item") << QStringLiteral("item") << BlockKind::Item;
}

void ScribeParserTests::boxKinds()
{
    QFETCH(QString, name);
    QFETCH(BlockKind, kind);
    const Document doc = parse(QStringLiteral("Before\n%1 (\n# Head\nBody\n)\nAfter").arg(name));
    QCOMPARE(doc.sections.size(), 1);
    const QList<Block> &blocks = doc.sections[0].columns[0].blocks;
    QCOMPARE(blocks.size(), 3); // text before, the box, text after
    QCOMPARE(blocks[0].kind, BlockKind::Markdown);
    QCOMPARE(blocks[1].kind, kind);
    QCOMPARE(blocks[1].columns, QStringList{QStringLiteral("# Head\nBody")});
    QCOMPARE(blocks[2].columns[0], QStringLiteral("After"));
}

void ScribeParserTests::barInsideABoxSplitsIt()
{
    const Document doc = parse(lines({"info (", "## One", "First", "|", "## Two", "Second", ")"}));
    QCOMPARE(onlyBlock(doc).kind, BlockKind::Info);
    QCOMPARE(onlyBlock(doc).columns,
             (QStringList{QStringLiteral("## One\nFirst"), QStringLiteral("## Two\nSecond")}));
}

void ScribeParserTests::blockNameCaseAndSpacing()
{
    for (const char *open : {"NOTE (", "note(", "  note  ("})
    {
        const Document doc = parse(QString::fromLatin1(open) + QStringLiteral("\nx\n)"));
        QCOMPARE(onlyBlock(doc).kind, BlockKind::Note);
    }
    // Text after the "(" makes it ordinary text (except for sticky).
    const Document text = parse(lines({"note (inline", "x", ")"}));
    QCOMPARE(onlyBlock(text).kind, BlockKind::Markdown);
}

void ScribeParserTests::unknownBlockNameIsText()
{
    const Document doc = parse(lines({"box (", "x", ")"}));
    QCOMPARE(onlyBlock(doc).kind, BlockKind::Markdown);
    QVERIFY(onlyMarkdown(doc).contains(QStringLiteral("box (")));
}

void ScribeParserTests::unterminatedBlockWarns()
{
    const Document doc = parse(lines({"note (", "never closed"}));
    QCOMPARE(doc.warnings, QStringList{QStringLiteral("Unterminated block 'note'")});
    QCOMPARE(onlyBlock(doc).kind, BlockKind::Note);
    QCOMPARE(onlyBlock(doc).columns[0], QStringLiteral("never closed"));
}

void ScribeParserTests::itemTraitLine()
{
    const Document doc = parse(lines({"item (", "# Thing", "## Creature 1", "-",
                                      "; Uncommon , Medium,,Fire", "**Perception** +5", ")"}));
    const QString md = onlyBlock(doc).columns[0];
    // The names trimmed, empty ones dropped, in a paragraph of their own.
    QCOMPARE(md, QStringLiteral("# Thing\n## Creature 1\n\n***\n\n\n") +
                     TraitRow::line({QStringLiteral("Uncommon"), QStringLiteral("Medium"),
                                     QStringLiteral("Fire")}) +
                     QStringLiteral("\n\n**Perception** +5"));
}

void ScribeParserTests::traitLineOnlyInItems()
{
    const Document doc = parse(lines({"note (", ";not,traits", ")"}));
    const QString marker = TraitRow::line({}); // what starts every trait line
    QVERIFY(!onlyBlock(doc).columns[0].contains(marker));
    QCOMPARE(onlyBlock(doc).columns[0], QStringLiteral(";not,traits"));
}

void ScribeParserTests::loneDashIsARule()
{
    const Document doc = parse(lines({"Paragraph", "-", "Next"}));
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("Paragraph\n\n***\n\nNext"));
}

void ScribeParserTests::singleNewlinesAreLineBreaks()
{
    const Document doc = parse(lines({"first   ", "second", "", "new paragraph"}));
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("first") + kBreak +
                                    QStringLiteral("second\n\nnew paragraph"));
    // A list item's next line continues it.
    const Document list = parse(lines({"* one", "more of one", "* two"}));
    QCOMPARE(onlyMarkdown(list), QStringLiteral("* one") + kBreak +
                                     QStringLiteral("more of one\n* two"));
    // Headings and HTML lines aren't joined.
    const Document heading = parse(lines({"# Title", "text", "<br>"}));
    QCOMPARE(onlyMarkdown(heading), QStringLiteral("# Title\ntext\n<br>"));
}

void ScribeParserTests::tablesAndListsAreNotJoined()
{
    const QString table = lines({"a | b", "--- | ---", "1 | 2"});
    QCOMPARE(onlyMarkdown(parse(table)), table);
    const QString list = lines({"text", "* item", "1. numbered"});
    QCOMPARE(onlyMarkdown(parse(list)), list);
}

void ScribeParserTests::indentedLineKeepsItsSpaces()
{
    const Document doc = parse(lines({"Strike", "  more", "plain"}));
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("Strike") + kBreak + kNbsp + kNbsp +
                                    QStringLiteral("more") + kBreak + QStringLiteral("plain"));
}

void ScribeParserTests::fencedCodeIsVerbatim()
{
    const Document doc = parse(lines({"```", "note (", "-", "two", "lines", "```", "after"}));
    QCOMPARE(doc.sections.size(), 1);
    QCOMPARE(onlyBlock(doc).kind, BlockKind::Markdown); // no note opened
    QCOMPARE(onlyMarkdown(doc), lines({"```", "note (", "-", "two", "lines", "```", "after"}));
    // Inside a box too.
    const Document box = parse(lines({"rules (", "~~~", "-", "~~~", ")"}));
    QCOMPARE(onlyBlock(box).columns[0], lines({"~~~", "-", "~~~"}));
}

void ScribeParserTests::comments()
{
    const Document doc = parse(lines({"one", "<!-- gone -->", "<!--", "# Hidden ((Hidden))",
                                      "also gone", "-->", "", "two"}));
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("one\n\ntwo"));
    QVERIFY(doc.toc.isEmpty());
}

void ScribeParserTests::percentHidesTheRest()
{
    const Document doc = parse(lines({"shown", "%", "hidden", "%", "still hidden"}));
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("shown"));
}

void ScribeParserTests::contentReferences()
{
    // A definition shows where it is written, and again at each {{name}}.
    const Document doc = parse(lines({"special {", "Shared text", "}", "", "{{special}}",
                                      "", "{{ special }}"}));
    QCOMPARE(onlyMarkdown(doc), QStringLiteral("Shared text\n\nShared text\n\nShared text"));
    QVERIFY(doc.warnings.isEmpty());

    // One defined in a comment or after "%" isn't shown there, but can be used.
    const Document hidden = parse(lines({"<!--", "ref {", "From a comment", "}", "-->",
                                         "{{ref}}", "%", "late {", "Late", "}"}));
    QCOMPARE(onlyMarkdown(hidden), QStringLiteral("From a comment"));

    // References can nest.
    const Document nested = parse(lines({"<!--", "a {", "{{b}}", "}", "b {", "deep", "}", "-->",
                                         "{{a}}"}));
    QCOMPARE(onlyMarkdown(nested), QStringLiteral("deep"));
}

void ScribeParserTests::contentReferenceErrors()
{
    const Document unknown = parse(QStringLiteral("{{nowhere}}"));
    QCOMPARE(unknown.warnings, QStringList{QStringLiteral("Unknown content reference 'nowhere'")});
    QCOMPARE(onlyMarkdown(unknown), QStringLiteral("*[missing reference: nowhere]*"));

    const Document loop = parse(lines({"<!--", "x {", "{{x}}", "}", "-->", "{{x}}"}));
    QVERIFY(loop.warnings.contains(QStringLiteral("Content reference 'x' nests too deeply")));
}

void ScribeParserTests::cssBracesAreNotReferences()
{
    const Document doc = parse(lines({"css (", ".page {", "  color: red;", "}", ")", "{{page}}"}));
    QVERIFY(doc.css.contains(QStringLiteral(".page {")));
    QVERIFY(doc.css.contains(QStringLiteral("color: red;")));
    QCOMPARE(doc.warnings, QStringList{QStringLiteral("Unknown content reference 'page'")});
}

void ScribeParserTests::sticky()
{
    const Document doc = parse(lines({"Text", "sticky(50 218", "First line", "", "Second line", ")"}));
    const QList<Block> &blocks = doc.sections[0].columns[0].blocks;
    QCOMPARE(blocks.size(), 2);
    QCOMPARE(blocks[1].kind, BlockKind::Sticky);
    QCOMPARE(blocks[1].position, QPointF(50, 218));
    QCOMPARE(blocks[1].columns[0], QStringLiteral("First line") + kBreak +
                                       QStringLiteral("Second line"));
    QVERIFY(doc.warnings.isEmpty());

    const Document noPosition = parse(lines({"sticky(", "x", ")"}));
    QCOMPARE(noPosition.warnings,
             QStringList{QStringLiteral("Sticky note without an X and Y position")});
    QCOMPARE(onlyBlock(noPosition).position, QPointF(0, 0));
}

void ScribeParserTests::windowsLineEndings()
{
    const Document doc = parse(QStringLiteral("note (\r\nx\r\n)\r\n/\r\ny"));
    QCOMPARE(doc.sections.size(), 2);
    QCOMPARE(doc.sections[0].columns[0].blocks[0].kind, BlockKind::Note);
    QCOMPARE(doc.sections[0].columns[0].blocks[0].columns[0], QStringLiteral("x"));
}

void ScribeParserTests::contentsEntries()
{
    const Document doc = parse(lines({
        "# Book ((Book))",          // 0
        "## Chapter ((+Chapter))",  // 1
        "### Part ((++ Part One ))",// 2
        "# Not marked",             // 3
        "Text ((not a heading))",   // 4
        "item (",                   // 5
        "# Goblin ((+Goblin))",     // 6
        ")",                        // 7
    }));
    QCOMPARE(doc.toc.size(), 4);
    const int levels[] = {0, 1, 2, 1};
    const char *texts[] = {"Book", "Chapter", "Part One", "Goblin"};
    const int sourceLines[] = {0, 1, 2, 6};
    for (int i = 0; i < 4; ++i)
    {
        QCOMPARE(doc.toc[i].level, levels[i]);
        QCOMPARE(doc.toc[i].text, QString::fromLatin1(texts[i]));
        QCOMPARE(doc.toc[i].line, sourceLines[i]);
    }
}

void ScribeParserTests::contentsAnchorsInMarkdown()
{
    // The marker is replaced by an anchor holding the entry's index, for
    // PageLayout to take out again; the visible heading loses the marker.
    const Document doc = parse(lines({"# One ((One))", "# Two ((+Two))", "Text"}));
    const QString md = onlyBlock(doc).columns[0];
    QCOMPARE(withoutTocTags(md), QStringLiteral("# One\n# Two\nText"));
    QStringList mdLines = md.split(QLatin1Char('\n'));
    QCOMPARE(mdLines.size(), 3);
    QCOMPARE(takeContentsAnchors(mdLines[0]), std::vector<int>{0});
    QCOMPARE(takeContentsAnchors(mdLines[1]), std::vector<int>{1});
    QCOMPARE(takeContentsAnchors(mdLines[2]), std::vector<int>{});
    QCOMPARE(mdLines, (QStringList{QStringLiteral("# One"), QStringLiteral("# Two"),
                                   QStringLiteral("Text")}));
}

void ScribeParserTests::contentsLinesSurviveComments()
{
    // Source lines count from the original text, whatever comments, "%" and
    // references remove or add before the heading.
    const Document doc = parse(lines({
        "<!--",                         // 0
        "a comment",                    // 1
        "-->",                          // 2
        "ref {",                        // 3
        "inserted",                     // 4
        "}",                            // 5
        "{{ref}}",                      // 6
        "# After ((After))",            // 7
    }));
    QCOMPARE(doc.toc.size(), 1);
    QCOMPARE(doc.toc[0].line, 7);
}

void ScribeParserTests::withoutTocTagsRemovesBothKinds()
{
    // Two entries on one heading ("# ((A))" then "# B ((B))" put both on
    // B), and a line tag the parser left: all three go.
    const QString tagged = QStringLiteral("# A") + QChar(0xE010) + QStringLiteral("12") +
                           QChar(0xE011) + QStringLiteral(" B") + QChar(0xE012) +
                           QStringLiteral("3") + QChar(0xE013) + QChar(0xE012) +
                           QStringLiteral("4") + QChar(0xE013);
    QCOMPARE(withoutTocTags(tagged), QStringLiteral("# A B"));
    QCOMPARE(withoutTocTags(QStringLiteral("plain")), QStringLiteral("plain"));
    QString line = tagged;
    QCOMPARE(takeContentsAnchors(line), (std::vector<int>{3, 4}));
    QCOMPARE(line, QStringLiteral("# A B"));
}

QTEST_MAIN(ScribeParserTests)
#include "ScribeParserTests.moc"
