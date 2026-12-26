#pragma once

#include <QCoreApplication>
#include <QDBusConnection>

namespace modernime {

// A disconnected session cannot be recovered. Headless sessions and desktops
// without a systemd user manager must also release all background processes.
inline bool quitOnBusDisconnect(QDBusConnection &bus, QCoreApplication &app) {
    return bus.isConnected() &&
           bus.connect({}, QStringLiteral("/org/freedesktop/DBus/Local"),
                       QStringLiteral("org.freedesktop.DBus.Local"), QStringLiteral("Disconnected"),
                       &app, SLOT(quit()));
}

} // namespace modernime
