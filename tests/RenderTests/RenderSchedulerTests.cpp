// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// scribe::RenderScheduler through its interface, with build jobs written in
// the test: they wait at a gate the test opens, may ignore their cancel
// flag (a build that finished just as it was cancelled), and report the
// thread they ran on. Covers when builds start and when renders are shown,
// that nothing older than the newest build or edit is ever shown, that a
// newer build cancels the one under way, and that layouts keep their build
// thread alive however long they're kept (run under AddressSanitizer after
// changing the scheduler). Qt's warning about the lazy layout timer the
// build thread can't start is dropped, from the build thread only.

#include "RenderTestHelpers.h"

#include "Rendering/RenderScheduler.h"

#include <QElapsedTimer>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QThread>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

using scribe::BuildJob;
using scribe::Render;
using scribe::RenderScheduler;
using scribe::RenderTiming;

namespace
{
    // Shared by the test and the jobs it hands out.
    struct Probe
    {
        std::mutex mutex;
        std::condition_variable changed;
        bool open = true;   // closed: jobs wait here (or until cancelled)
        int started = 0;    // jobs that began
        int finished = 0;   // jobs that returned
        int sawCancel = 0;  // jobs that found their cancel flag set
        QThread *thread = nullptr; // where the last job ran

        void setOpen(bool value)
        {
            {
                const std::lock_guard<std::mutex> lock(mutex);
                open = value;
            }
            changed.notify_all();
        }
        bool waitFor(const std::function<bool()> &condition, int ms = 5000)
        {
            std::unique_lock<std::mutex> lock(mutex);
            return changed.wait_for(lock, std::chrono::milliseconds(ms), condition);
        }
    };
} // namespace

class RenderSchedulerTests : public QObject
{
    Q_OBJECT

    std::shared_ptr<Probe> probe;
    QString source;            // what the next build lays out; its title
    bool honourCancel = true;  // false: the job finishes regardless
    std::unique_ptr<RenderScheduler> scheduler;
    QStringList shown;         // titles, in the order shown
    std::shared_ptr<const scribe::PageLayout> lastLayout;
    QElapsedTimer clock;
    qint64 lastShownAt = -1;

    void make(RenderTiming timing)
    {
        scheduler = std::make_unique<RenderScheduler>([this] { return job(); }, timing);
        connect(scheduler.get(), &RenderScheduler::shown, this, [this](const Render &render) {
            shown << render.title;
            lastLayout = render.layout;
            lastShownAt = clock.elapsed();
        });
    }
    BuildJob job()
    {
        return [probe = probe, text = source, honour = honourCancel](const std::atomic<bool> *cancel) {
            Render render;
            render.title = text;
            {
                std::unique_lock<std::mutex> lock(probe->mutex);
                ++probe->started;
                probe->thread = QThread::currentThread();
                probe->changed.notify_all();
                // Waits for the gate; a real build stops within a section
                // when cancelled, so this does too.
                while (!probe->open && !(honour && cancel->load()))
                {
                    probe->changed.wait_for(lock, std::chrono::milliseconds(5));
                }
            }
            const bool cancelled = cancel->load();
            if (!(honour && cancelled))
            {
                render.layout = scribe::PageLayout::build(scribe::parse(text), scribe::PageSpec{},
                                                          scribe::Theme::pathfinder());
            }
            {
                const std::lock_guard<std::mutex> lock(probe->mutex);
                ++probe->finished;
                probe->sawCancel += cancelled ? 1 : 0;
            }
            probe->changed.notify_all();
            return render;
        };
    }
    int started()
    {
        const std::lock_guard<std::mutex> lock(probe->mutex);
        return probe->started;
    }
    int finished()
    {
        const std::lock_guard<std::mutex> lock(probe->mutex);
        return probe->finished;
    }

    private slots:
    void init()
    {
        probe = std::make_shared<Probe>();
        source = QStringLiteral("A");
        honourCancel = true;
        shown.clear();
        lastLayout.reset();
        lastShownAt = -1;
        clock.start();
        // The build thread has no event dispatcher, so Qt can't start the
        // timer QTextDocumentLayout leaves the rest of a long text to.
        QTest::failOnWarning(QRegularExpression(QStringLiteral("^QBasicTimer::start")));
    }
    void cleanup()
    {
        if (probe)
        {
            probe->setOpen(true);
        }
        scheduler.reset();
        lastLayout.reset();
    }

    void editsWaitForAPause();
    void shownAfterAQuietSpell();
    void quietSpellOfZeroShowsAtOnce();
    void rebuildNowShowsAtOnce();
    void newerBuildCancelsTheOneUnderWay();
    void staleBuildIsNeverShown();
    void editDropsTheBuildUnderWay();
    void layoutKeepsItsThreadAlive();
    void deletingMidBuildReturnsPromptly();
    void renderQueuedAtDeletionIsFreed();
    void longTextBuildsQuietly();
    void timerWarningElsewhereStillShown();
};

// Edits closer together than buildDelay start no build; the pause after
// them starts exactly one, shown once.
void RenderSchedulerTests::editsWaitForAPause()
{
    make({80, 0});
    for (int i = 0; i < 10; ++i)
    {
        scheduler->edited();
        QTest::qWait(20);
    }
    QCOMPARE(started(), 0);
    QTRY_COMPARE(shown.size(), 1);
    QTest::qWait(200);
    QCOMPARE(started(), 1);
    QCOMPARE(shown, QStringList{QStringLiteral("A")});
    QVERIFY(lastLayout && !lastLayout->pages().empty());
}

void RenderSchedulerTests::shownAfterAQuietSpell()
{
    make({10, 300});
    scheduler->edited();
    const qint64 editAt = clock.elapsed();
    // Builds after edits start on a timer: wait with the event loop running.
    QTRY_COMPARE(finished(), 1);
    QCOMPARE(shown.size(), 0); // done, waiting for the quiet spell
    QTRY_COMPARE_WITH_TIMEOUT(shown.size(), 1, 3000);
    const qint64 waited = lastShownAt - editAt;
    QVERIFY2(waited >= 295 && waited < 1000, qPrintable(QString::number(waited)));
}

// pf2monster's preview: a quiet spell of 0 shows each build when done.
void RenderSchedulerTests::quietSpellOfZeroShowsAtOnce()
{
    make({10, 0});
    scheduler->edited();
    const qint64 editAt = clock.elapsed();
    QTRY_COMPARE(shown.size(), 1);
    QVERIFY2(lastShownAt - editAt < 250, qPrintable(QString::number(lastShownAt - editAt)));
}

// An edit just before doesn't hold back a rebuildNow() render.
void RenderSchedulerTests::rebuildNowShowsAtOnce()
{
    make({10, 1000});
    scheduler->edited();
    const qint64 editAt = clock.elapsed();
    scheduler->rebuildNow();
    QTRY_COMPARE(shown.size(), 1);
    QVERIFY2(lastShownAt - editAt < 500, qPrintable(QString::number(lastShownAt - editAt)));
    QTest::qWait(100);
    QCOMPARE(started(), 1); // the edit's own build was replaced
}

void RenderSchedulerTests::newerBuildCancelsTheOneUnderWay()
{
    make({10, 0});
    probe->setOpen(false);
    scheduler->rebuildNow();
    QVERIFY(probe->waitFor([&] { return probe->started == 1; }));
    source = QStringLiteral("B");
    scheduler->rebuildNow(); // cancels A, which then stops at the gate
    QVERIFY(probe->waitFor([&] { return probe->finished == 1; }));
    QCOMPARE(probe->sawCancel, 1);
    probe->setOpen(true);
    QTRY_COMPARE(shown, QStringList{QStringLiteral("B")});

    // An edit cancels the build under way too.
    probe->setOpen(false);
    source = QStringLiteral("C");
    scheduler->rebuildNow();
    QVERIFY(probe->waitFor([&] { return probe->started == 3; }));
    scheduler->edited();
    QVERIFY(probe->waitFor([&] { return probe->finished == 3; }));
    QCOMPARE(probe->sawCancel, 2);
}

// A build that finishes although a newer one started (it was past its last
// cancel check) is never shown.
void RenderSchedulerTests::staleBuildIsNeverShown()
{
    make({10, 0});
    honourCancel = false;
    probe->setOpen(false);
    scheduler->rebuildNow();
    QVERIFY(probe->waitFor([&] { return probe->started == 1; }));
    source = QStringLiteral("B");
    scheduler->rebuildNow();
    probe->setOpen(true); // A finishes, then B runs
    QTRY_COMPARE(shown.size(), 1);
    QTest::qWait(300);
    QCOMPARE(shown, QStringList{QStringLiteral("B")});
    QCOMPARE(started(), 2);
}

// The same after an edit: a build that was under way when the text changed
// is out of date, even before the edit's own build starts.
void RenderSchedulerTests::editDropsTheBuildUnderWay()
{
    make({300, 50});
    honourCancel = false;
    probe->setOpen(false);
    scheduler->edited();
    QTRY_COMPARE_WITH_TIMEOUT(started(), 1, 3000);
    source = QStringLiteral("B");
    scheduler->edited(); // B's build starts 300 ms from here
    probe->setOpen(true); // A finishes now, ignoring its cancel flag
    QVERIFY(probe->waitFor([&] { return probe->finished == 1; }));
    QTRY_COMPARE_WITH_TIMEOUT(shown.size(), 1, 3000);
    QTest::qWait(200);
    QCOMPARE(shown, QStringList{QStringLiteral("B")});
}

// A layout kept after the scheduler is gone still has its thread (and its
// font engines); the thread ends when the last layout goes.
void RenderSchedulerTests::layoutKeepsItsThreadAlive()
{
    make({10, 0});
    scheduler->rebuildNow();
    QTRY_COMPARE(shown.size(), 1);
    QPointer<QThread> thread = probe->thread;
    QVERIFY(thread);
    QVERIFY(thread != QThread::currentThread());
    scheduler.reset();
    QVERIFY(thread);
    QVERIFY(thread->isRunning());
    QImage image(200, 200, QImage::Format_ARGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        lastLayout->paintPage(painter, 0);
    }
    lastLayout.reset();
    QVERIFY(!thread); // joined and deleted
}

void RenderSchedulerTests::deletingMidBuildReturnsPromptly()
{
    make({10, 0});
    probe->setOpen(false); // the job waits until it's cancelled
    scheduler->rebuildNow();
    QVERIFY(probe->waitFor([&] { return probe->started == 1; }));
    QPointer<QThread> thread = probe->thread;
    QElapsedTimer deleting;
    deleting.start();
    scheduler.reset();
    QVERIFY2(deleting.elapsed() < 1000, qPrintable(QString::number(deleting.elapsed())));
    QCOMPARE(probe->finished, 1);
    QVERIFY(!thread); // no layout kept it
    QVERIFY(shown.isEmpty());
}

// A render finished but not yet delivered when the scheduler goes: it's
// dropped, and its layout freed before the thread ends.
void RenderSchedulerTests::renderQueuedAtDeletionIsFreed()
{
    make({10, 0});
    scheduler->rebuildNow();
    // Without running the event loop, so the render stays queued.
    QVERIFY(probe->waitFor([&] { return probe->finished == 1; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    QPointer<QThread> thread = probe->thread;
    QVERIFY(thread && thread->isRunning());
    scheduler.reset();
    QVERIFY(!thread);
    QCoreApplication::processEvents();
    QVERIFY(shown.isEmpty());
}

// A document long enough that Qt lays out its start and leaves the rest to
// a timer (frameBoundingRect finishes it instead): no warning about that
// timer from the build thread.
void RenderSchedulerTests::longTextBuildsQuietly()
{
    make({10, 0});
    // A long statblock: one text document of many blocks.
    source = QStringLiteral("item (\n# Long Beast\n## Creature 5\n-\n**Perception** +12\n");
    for (int i = 0; i < 400; ++i)
    {
        source += QStringLiteral("Paragraph %1 of a long description, with enough words in it that "
                                 "the layout has real lines to break.\n\n")
                      .arg(i);
    }
    source += QStringLiteral(")\n");
    scheduler->rebuildNow();
    QTRY_COMPARE(shown.size(), 1);
    QVERIFY(lastLayout && !lastLayout->pages().empty());
}

// Only the build thread's copy of that warning is dropped: the same text
// from any other thread still gets through.
void RenderSchedulerTests::timerWarningElsewhereStillShown()
{
    make({10, 0}); // the filter is in place once a scheduler exists
    const char *text = "QBasicTimer::start: current thread's event dispatcher has already been destroyed";
    QTest::ignoreMessage(QtWarningMsg, text); // fails unless it's printed
    qWarning("%s", text);
    QTest::ignoreMessage(QtWarningMsg, text);
    std::thread other([text] { qWarning("%s", text); });
    other.join();
}

RENDER_TEST_MAIN(RenderSchedulerTests)
#include "RenderSchedulerTests.moc"
