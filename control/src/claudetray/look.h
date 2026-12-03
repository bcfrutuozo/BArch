// Windows 11's look for barch-claude's panel: light or dark as the apps are, and the accent the controls use (WinUI's
// AccentFillColorDefault: the accent palette's Light 2 in dark mode, Dark 1 in light mode). The window gets the frame
// DWM gives a flyout: round corners, its border and shadow, in the mode's colors. Its background is the solid one
// Windows' flyouts fall back to (drawn by the panel): DWM's acrylic is not applied to a tool popup like this one, which
// showed its frame's gray instead, under white text in dark mode (2026-12-03).
#pragma once
#include <QColor>
#include <QObject>

class QWindow;

class SystemLook : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
public:
    explicit SystemLook(QObject *parent = nullptr);
    bool dark() const { return m_dark; }
    QColor accent() const { return m_accent; }

    // the taskbar's mode (the tray icon's ink), which may differ from the apps'
    static bool lightTaskbar();
    // Fluent's caution and critical colors, for the panel and the tray icon
    static QColor caution(bool dark) { return dark ? QColor("#fce100") : QColor("#9d5d00"); }
    static QColor critical(bool dark) { return dark ? QColor("#ff99a4") : QColor("#c42b1c"); }

    // reads the mode and the accent again, and gives the window DWM's frame for them
    void refresh();
    void dress(QWindow *w);

signals:
    void changed();

private:
    bool m_dark = true;
    QColor m_accent{"#4cc2ff"};
    QWindow *m_window = nullptr;
};
