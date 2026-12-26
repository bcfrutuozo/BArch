#include "nowplaying.h"

#include <QPointer>
#include <QCoreApplication>
#include <QThreadPool>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>

NowPlaying::NowPlaying(QObject *parent) : QObject(parent) {
    connect(&m_timer, &QTimer::timeout, this, &NowPlaying::ask);
    m_timer.start(5000);
    ask();
}

// WinRT's calls block: on another thread, one at a time (not std::thread: its <process.h> is found in src/compat)
void NowPlaying::ask() {
    if (m_asking) return;
    m_asking = true;
    QThreadPool::globalInstance()->start([self = QPointer<NowPlaying>(this)] {
        QString title;
        bool playing = false;
        try {
            using namespace winrt::Windows::Media::Control;
            winrt::init_apartment();
            const auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
            if (const auto session = manager.GetCurrentSession()) {
                title = QString::fromStdWString(std::wstring(session.TryGetMediaPropertiesAsync().get().Title()));
                playing = session.GetPlaybackInfo().PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
            }
        } catch (...) {}          // no player, or one that does not answer: no widget
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, title, playing] {
            if (!self) return;
            self->m_asking = false;
            if (self->m_title == title && self->m_playing == playing) return;
            self->m_title = title;
            self->m_playing = playing;
            emit self->changed();
        }, Qt::QueuedConnection);
    });
}
