// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Writes a hash of every page of each document, in every theme, with and
// without compact spacing: one file per document and variant in OUTDIR,
// "page hash" per line. Two builds' outputs compared show exactly which
// pages a change moved (see compare_renders.sh). Not a ctest test: the
// pixels depend on the fonts installed, so hashes are only comparable
// between runs on the same machine. Run from the project root, so ./fonts
// loads as it does for the app.
//
//   RenderHashes OUTDIR DOCUMENT.md...

#include "Rendering/Fonts.h"
#include "Rendering/PageLayout.h"
#include "Rendering/ScribeParser.h"
#include "Rendering/Theme.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>

#include <cstdio>

int main(int argc, char **argv)
{
    scribe::hideBrokenInstalledFonts();
    QApplication app(argc, argv);
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: RenderHashes OUTDIR DOCUMENT.md...\n");
        return 2;
    }
    scribe::loadFonts();
    const QDir out(QString::fromLocal8Bit(argv[1]));
    if (!out.mkpath(QStringLiteral(".")))
    {
        std::fprintf(stderr, "cannot create %s\n", argv[1]);
        return 1;
    }
    int pages = 0;
    for (int arg = 2; arg < argc; ++arg)
    {
        const QFileInfo info(QString::fromLocal8Bit(argv[arg]));
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
        {
            std::fprintf(stderr, "cannot read %s\n", argv[arg]);
            return 1;
        }
        const scribe::Document doc = scribe::parse(QString::fromUtf8(file.readAll()));
        for (const scribe::Theme::Preset &preset : scribe::Theme::presets())
        {
            for (const bool compact : {false, true})
            {
                scribe::Theme theme = preset.make();
                theme.compactSpacing = compact;
                const auto layout = scribe::PageLayout::build(doc, scribe::PageSpec{}, theme,
                                                              info.absolutePath());
                QFile hashes(out.filePath(QStringLiteral("%1-%2%3.txt")
                                              .arg(info.completeBaseName(),
                                                   QString::fromLatin1(preset.key),
                                                   compact ? QStringLiteral("-compact")
                                                           : QString())));
                if (!hashes.open(QIODevice::WriteOnly))
                {
                    std::fprintf(stderr, "cannot write %s\n", qPrintable(hashes.fileName()));
                    return 1;
                }
                for (int i = 0; i < static_cast<int>(layout->pages().size()); ++i)
                {
                    QImage image(QSize(qRound(layout->spec().width * 1.5),
                                       qRound(layout->spec().height * 1.5)),
                                 QImage::Format_ARGB32);
                    image.fill(Qt::white);
                    QPainter p(&image);
                    p.setRenderHint(QPainter::Antialiasing);
                    p.scale(1.5, 1.5);
                    layout->paintPage(p, i);
                    p.end();
                    const QByteArray bits(reinterpret_cast<const char *>(image.constBits()),
                                          image.sizeInBytes());
                    hashes.write(QByteArray::number(i + 1) + ' ' +
                                 QCryptographicHash::hash(bits, QCryptographicHash::Md5).toHex() +
                                 '\n');
                    ++pages;
                }
            }
        }
    }
    std::printf("%d pages hashed into %s\n", pages, argv[1]);
    return 0;
}
