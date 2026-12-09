// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#pragma once

#include "Rendering/PageLayout.h"
#include "Rendering/ScribeParser.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace scribe
{
    // A finished layout of the text as it was when its build started, with
    // what the window shows beside it.
    struct Render
    {
        std::shared_ptr<PageLayout> layout; // null: the build was cancelled
        QString title;
        QString warning;
        QList<TocEntry> toc;
    };

    // Builds a layout on the build thread. Gets the build's cancel flag (pass
    // it to PageLayout::build) and returns a render with no layout when
    // cancelled.
    using BuildJob = std::function<Render(const std::atomic<bool> *cancel)>;

    struct RenderTiming
    {
        int buildDelay = 100;      // ms after the last edit
        int quietBeforeShow = 300; // ms without edits; 0 shows at once
    };

    // Builds layouts in the background while the preview keeps showing the
    // last one, and decides when a new one is shown:
    //   - after edited(), a build starts once edits pause for buildDelay,
    //     and its render is shown once there have been no edits for
    //     quietBeforeShow (the preview doesn't change under a sentence
    //     being written);
    //   - after rebuildNow(), the build starts at once and is shown as soon
    //     as it's done (opening a file, changing the theme);
    //   - only the newest build is ever shown: a newer build or an edit
    //     cancels the one under way and drops any render not yet shown.
    //
    // All builds run on one long-lived thread. Every layout handed out
    // keeps that thread alive, since the layout uses its font engines (see
    // textEngineMutex()), so callers may keep a layout after the scheduler
    // is gone and free them in any order. Use from the GUI thread.
    class RenderScheduler : public QObject
    {
        Q_OBJECT

        public:
        // `snapshot` runs on the GUI thread as each build starts, and returns
        // the job to run with copies of what it needs (text, theme, ...).
        explicit RenderScheduler(std::function<BuildJob()> snapshot,
                                 RenderTiming timing = {}, QObject *parent = nullptr);
        // Cancels the build under way and waits for it (it stops within a
        // section). Renders not yet shown are dropped.
        ~RenderScheduler() override;

        void edited();
        void rebuildNow();

        signals:
        void shown(const scribe::Render &render);

        private:
        class BuildThread;

        void startBuild(bool showAtOnce);
        void buildFinished(int generation, const Render &render);
        void showPending();

        std::function<BuildJob()> snapshot_;
        RenderTiming timing_;
        std::shared_ptr<BuildThread> thread_;
        QTimer buildTimer_;
        QTimer showTimer_;
        QElapsedTimer sinceEdit_;
        int generation_ = 0;  // of the newest build, or bumped by an edit
        int showAtOnce_ = -1; // a build to show without waiting for a pause
        std::shared_ptr<std::atomic<bool>> cancel_; // of the newest build
        std::optional<Render> pending_; // done, waiting for a pause
        int pendingGeneration_ = 0;
    };
} // namespace scribe
