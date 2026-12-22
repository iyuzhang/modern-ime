#pragma once

#include <QDBusMessage>

namespace modernime::fcitxbus {

inline const auto kService = QStringLiteral("org.fcitx.Fcitx5");
inline const auto kPath = QStringLiteral("/controller");
inline const auto kInterface = QStringLiteral("org.fcitx.Fcitx.Controller1");

inline QDBusMessage controllerCall(const QString &method, const QString &destination = kService) {
    auto message = QDBusMessage::createMethodCall(destination, kPath, kInterface, method);
    message.setAutoStartService(false);
    return message;
}

} // namespace modernime::fcitxbus
