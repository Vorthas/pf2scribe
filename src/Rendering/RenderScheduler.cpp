// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#include "Rendering/RenderScheduler.h"

#include <QCoreApplication>

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

namespace scribe
{
    namespace
    {
        // Qt lays out the start of a long text and starts a timer for the
        // rest (Theme::finishLayout's frameBoundingRect finishes it
        // instead). The build thread is a std::thread with no Qt event
        // dispatcher, so that timer can't start and Qt warns, several times
        // per build: spam in the terminal. Only that warning, and only from
        // the build thread, is dropped; everything else goes on to the
        // handler that was there before.
        thread_local bool onBuildThread = false;
        std::atomic<QtMessageHandler> previousHandler{nullptr};

        void dropBuildThreadTimerWarning(QtMsgType type, const QMessageLogContext &context,
                                         const QString &message)
        {
            if (onBuildThread && type == QtWarningMsg &&
                message == QLatin1String("QBasicTimer::start: current thread's event "
                                         "dispatcher has already been destroyed"))
            {
                return;
            }
            if (const QtMessageHandler previous = previousHandler.load())
            {
                previous(type, context, message);
            }
            else
            {
                std::fprintf(stderr, "%s\n", qPrintable(qFormatLogMessage(type, context, message)));
            }
        }

        // Once per process, before the first build thread starts.
        void installMessageFilter()
        {
            static std::once_flag once;
            std::call_once(once, [] {
                previousHandler.store(qInstallMessageHandler(dropBuildThreadTimerWarning));
            });
        }
    } // namespace

    // One thread that runs build jobs one at a time. A job given while
    // another runs waits; a newer one replaces it before it starts. Ends
    // (and is joined) when its last owner lets go: the scheduler and every
    // layout built on it. A std::thread, so ThreadSanitizer sees the join.
    class RenderScheduler::BuildThread
    {
        public:
        BuildThread() : thread_(start()) {}
        ~BuildThread()
        {
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                stop_ = true;
            }
            wake_.notify_all();
            if (std::this_thread::get_id() == thread_.get_id())
            {
                // Can't join itself. Owners are kept so that this can't
                // happen, but leaking beats a deadlock.
                thread_.detach();
                return;
            }
            thread_.join();
        }

        void run(std::function<void()> job)
        {
            std::function<void()> replaced;
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                replaced = std::move(next_);
                next_ = std::move(job);
            }
            wake_.notify_all();
        }
        // Drops the job not yet started and waits for the one under way.
        void finishCurrent()
        {
            std::function<void()> dropped;
            std::unique_lock<std::mutex> lock(mutex_);
            dropped = std::move(next_);
            next_ = nullptr;
            idle_.wait(lock, [this] { return !busy_; });
        }

        private:
        std::thread start()
        {
            installMessageFilter();
            return std::thread([this] { loop(); });
        }
        void loop()
        {
            onBuildThread = true;
            std::unique_lock<std::mutex> lock(mutex_);
            for (;;)
            {
                wake_.wait(lock, [this] { return stop_ || next_; });
                if (stop_)
                {
                    return;
                }
                std::function<void()> job = std::move(next_);
                next_ = nullptr;
                busy_ = true;
                lock.unlock();
                job();
                job = nullptr;
                lock.lock();
                busy_ = false;
                idle_.notify_all();
            }
        }

        std::mutex mutex_;
        std::condition_variable wake_;
        std::condition_variable idle_;
        std::function<void()> next_;
        bool busy_ = false;
        bool stop_ = false;
        std::thread thread_; // last: starts once the rest is ready
    };

    RenderScheduler::RenderScheduler(std::function<BuildJob()> snapshot,
                                     RenderTiming timing, QObject *parent)
        : QObject(parent), snapshot_(std::move(snapshot)), timing_(timing),
          thread_(std::make_shared<BuildThread>())
    {
        buildTimer_.setSingleShot(true);
        buildTimer_.setInterval(timing_.buildDelay);
        connect(&buildTimer_, &QTimer::timeout, this, [this] { startBuild(false); });
        showTimer_.setSingleShot(true);
        connect(&showTimer_, &QTimer::timeout, this, &RenderScheduler::showPending);
        sinceEdit_.start();
    }

    RenderScheduler::~RenderScheduler()
    {
        if (cancel_)
        {
            cancel_->store(true);
        }
        thread_->finishCurrent();
        // A finished render still queued for this object is dropped with
        // it; its layout keeps the thread alive until then.
    }

    void RenderScheduler::edited()
    {
        // Anything built or being built is out of date now.
        sinceEdit_.restart();
        ++generation_;
        if (cancel_)
        {
            cancel_->store(true);
        }
        pending_.reset();
        showTimer_.stop();
        buildTimer_.start();
    }

    void RenderScheduler::rebuildNow()
    {
        startBuild(true);
    }

    // Builds a snapshot of the source on the build thread, cancelling the
    // build before it.
    void RenderScheduler::startBuild(bool showAtOnce)
    {
        buildTimer_.stop();
        showTimer_.stop();
        pending_.reset();
        if (cancel_)
        {
            cancel_->store(true);
        }
        cancel_ = std::make_shared<std::atomic<bool>>(false);
        const int generation = ++generation_;
        if (showAtOnce)
        {
            showAtOnce_ = generation;
        }

        // Frees the layout, then lets go of the thread its fonts belong to
        // (members go in reverse order, too).
        struct KeepThread
        {
            std::shared_ptr<BuildThread> thread;
            std::shared_ptr<PageLayout> layout;
            void operator()(PageLayout *)
            {
                layout.reset();
                thread.reset();
            }
        };

        thread_->run([this, generation, cancel = cancel_, job = snapshot_(),
                      thread = std::weak_ptr<BuildThread>(thread_)] {
            Render render = job(cancel.get());
            if (!render.layout)
            {
                return; // cancelled
            }
            render.layout->moveToThread(QCoreApplication::instance()->thread());
            PageLayout *raw = render.layout.get();
            KeepThread keep{thread.lock(), std::move(render.layout)};
            render.layout = std::shared_ptr<PageLayout>(raw, std::move(keep));
            QMetaObject::invokeMethod(
                this,
                [this, generation, render = std::move(render)] {
                    buildFinished(generation, render);
                },
                Qt::QueuedConnection);
        });
    }

    void RenderScheduler::buildFinished(int generation, const Render &render)
    {
        if (generation != generation_)
        {
            return; // a newer build or an edit came after it
        }
        pending_ = render;
        pendingGeneration_ = generation;
        showPending();
    }

    // Shows the finished build, once there have been no edits for a moment.
    void RenderScheduler::showPending()
    {
        if (!pending_)
        {
            return;
        }
        const qint64 quiet = sinceEdit_.elapsed();
        if (pendingGeneration_ != showAtOnce_ && quiet < timing_.quietBeforeShow)
        {
            showTimer_.start(static_cast<int>(timing_.quietBeforeShow - quiet));
            return;
        }
        const Render render = std::move(*pending_);
        pending_.reset();
        emit shown(render);
    }
} // namespace scribe
