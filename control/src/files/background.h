// Work off the window's thread that can outlive who asked: a share that stopped answering must not hold the window, nor its end.
#pragma once
#include <QCoreApplication>
#include <QMetaObject>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

namespace files {

inline QThreadPool *pool() {
    static QThreadPool *p = [] { auto *t = new QThreadPool; t->setMaxThreadCount(16); return t; }();          // never waited for at the end
    return p;
}

// a job's link to its owner: `stopped` once the owner asked for something newer or is gone
class Job {
public:
    std::atomic<bool> stopped{false};
    // in the window's thread, only if still wanted
    static void deliver(const std::shared_ptr<Job> &job, std::function<void()> f) {
        if (job->stopped) return;
        if (auto *app = QCoreApplication::instance())
            QMetaObject::invokeMethod(app, [job, f = std::move(f)] { if (!job->stopped) f(); }, Qt::QueuedConnection);
    }
};
using JobPtr = std::shared_ptr<Job>;

// replaces the job in `slot`, stopping the one before
inline JobPtr renew(JobPtr &slot) {
    if (slot) slot->stopped = true;
    slot = std::make_shared<Job>();
    return slot;
}

}  // namespace files
