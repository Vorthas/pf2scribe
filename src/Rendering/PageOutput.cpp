// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#include "Rendering/PageOutput.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPdfWriter>
#include <QtMath>

namespace scribe
{
    QPageSize pdfPageSize(const PageSpec &spec)
    {
        return QPageSize(QSizeF(spec.width, spec.height), QPageSize::Point);
    }

    bool writePdf(const PageLayout &layout, const QString &path, const QString &title,
                  const std::function<void(int done, int total)> &pageDone)
    {
        QPdfWriter writer(path);
        writer.setResolution(72); // 1 painter unit == 1 pt, as in the layout
        writer.setPageSize(pdfPageSize(layout.spec()));
        writer.setPageMargins(QMarginsF(0, 0, 0, 0));
        if (!title.isEmpty())
        {
            writer.setTitle(title);
        }
        writer.setCreator(QGuiApplication::applicationDisplayName());
        QPainter painter(&writer);
        if (!painter.isActive())
        {
            return false;
        }
        const int count = static_cast<int>(layout.pages().size());
        for (int i = 0; i < count; ++i)
        {
            if (i > 0)
            {
                writer.newPage();
            }
            layout.paintPage(painter, i);
            if (pageDone)
            {
                pageDone(i + 1, count);
            }
        }
        return painter.end();
    }

    QImage renderPage(const PageLayout &layout, int page, qreal dpi)
    {
        const qreal scale = dpi / 72.0;
        QImage image(qCeil(layout.spec().width * scale), qCeil(layout.spec().height * scale),
                     QImage::Format_RGB32);
        image.setDotsPerMeterX(qRound(dpi / 0.0254));
        image.setDotsPerMeterY(qRound(dpi / 0.0254));
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.scale(scale, scale);
        layout.paintPage(painter, page);
        return image;
    }
} // namespace scribe
