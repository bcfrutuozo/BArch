#include "hyprland.h"

Hyprland::Hyprland(QObject *parent) : QObject(parent) {
    const QString signature = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (signature.isEmpty()) return;
    connect(&m_socket, &QLocalSocket::readyRead, this, [this] {
        while (m_socket.canReadLine()) {
            const QString line = QString::fromUtf8(m_socket.readLine()).chopped(1);
            const qsizetype i = line.indexOf(QLatin1String(">>"));
            if (i > 0) emit rawEvent({{"name", line.first(i)}, {"data", line.sliced(i + 2)}});
        }
    });
    m_socket.connectToServer(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + signature + "/.socket2.sock", QIODevice::ReadOnly);
}
