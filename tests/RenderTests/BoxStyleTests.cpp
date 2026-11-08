// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The boxes (info, rules, note, sample, math) in each theme: each one's
// background colour right beside its text, and the sample's own styling
// against the note's: its first heading centred, its other headings left
// like its text (a note centres them all), and its text larger.

#include "RenderTestHelpers.h"

#include <QApplication>

namespace
{
    const QString kBoxes = QStringLiteral(
        "info (\n# InfoOne\n## InfoTwo\nInfoBody text in the box.\n)\n\n"
        "rules (\n# RulesOne\n## RulesTwo\nRulesBody text in the box.\n)\n\n"
        "note (\n# NoteOne\n## NoteTwo\nNoteBody text in the box.\n)\n\n"
        "sample(\n# SampleOne\n## SampleTwo\nSampleBody text in the box.\n)\n\n"
        "math (\nMathBody\n)\n");

    constexpr qreal kScale = 2; // pixels per point when painted
} // namespace

class BoxStyleTests : public QObject
{
    Q_OBJECT

    private slots:
    void boxes_data()
    {
        QTest::addColumn<QString>("theme");
        for (const scribe::Theme::Preset &preset : scribe::Theme::presets())
        {
            QTest::newRow(preset.key) << QString::fromLatin1(preset.key);
        }
    }
    void boxes();
};

void BoxStyleTests::boxes()
{
    QFETCH(QString, theme);
    const auto l = rendertest::layout(kBoxes, theme);
    const scribe::Theme t = scribe::Theme::preset(theme);
    auto at = [&](const char *word) {
        const auto spots = rendertest::find(*l, QString::fromLatin1(word));
        [[maybe_unused]] const bool found = !spots.empty();
        return spots.empty() ? rendertest::Spot{-1, {}} : spots.front();
    };

    // Background colour: 2 pt left of each box's text, inside its padding.
    const struct
    {
        const char *word;
        scribe::Role role;
    } boxes[] = {{"InfoBody", scribe::Role::Info},   {"RulesBody", scribe::Role::Rules},
                 {"NoteBody", scribe::Role::Note},   {"SampleBody", scribe::Role::Sample},
                 {"MathBody", scribe::Role::Math}};
    QHash<int, QImage> pages;
    for (const auto &box : boxes)
    {
        const rendertest::Spot spot = at(box.word);
        QVERIFY2(spot.page >= 0, box.word);
        if (!pages.contains(spot.page))
        {
            pages.insert(spot.page, rendertest::paint(*l, spot.page, kScale));
        }
        const QPointF probe(spot.rect.left() - 2, spot.rect.center().y());
        const QColor got = pages[spot.page].pixelColor((probe * kScale).toPoint());
        const QColor want = t.boxStyle(box.role).fill;
        QVERIFY2(qAbs(got.red() - want.red()) <= 2 && qAbs(got.green() - want.green()) <= 2 &&
                     qAbs(got.blue() - want.blue()) <= 2,
                 qPrintable(QStringLiteral("%1 box: %2 beside its text, want %3")
                                .arg(QString::fromLatin1(box.word), got.name(), want.name())));
    }

    // The sample against the note.
    const qreal sampleText = at("SampleBody").rect.left();
    QVERIFY2(qAbs(at("SampleTwo").rect.left() - sampleText) < 1,
             "a sample's second heading is left-aligned like its text");
    QVERIFY2(at("SampleOne").rect.left() > sampleText + 15, "a sample's first heading is centred");
    const qreal noteText = at("NoteBody").rect.left();
    QVERIFY2(at("NoteTwo").rect.left() > noteText + 15, "a note's headings are all centred");
    QVERIFY2(at("SampleBody").rect.height() > at("NoteBody").rect.height(),
             qPrintable(QStringLiteral("sample text %1 pt tall, note text %2 pt")
                            .arg(at("SampleBody").rect.height())
                            .arg(at("NoteBody").rect.height())));
}

RENDER_TEST_MAIN(BoxStyleTests)
#include "BoxStyleTests.moc"
