#pragma once

#include <QDBusMessage>
#include <QDBusVariant>

namespace modernime::fcitxbus {

inline const auto kService = QStringLiteral("org.fcitx.Fcitx5");
inline const auto kPath = QStringLiteral("/controller");
inline const auto kInterface = QStringLiteral("org.fcitx.Fcitx.Controller1");

inline QDBusMessage controllerCall(const QString &method, const QString &destination = kService) {
    auto message = QDBusMessage::createMethodCall(destination, kPath, kInterface, method);
    message.setAutoStartService(false);
    return message;
}

inline QDBusMessage setupRequest(const char *path, const QVariant &value, const QString &destination = kService) {
    auto message = controllerCall(QStringLiteral("SetConfig"), destination);
    message << QStringLiteral("fcitx://config/addon/modernime/") + QString::fromLatin1(path)
            << QVariant::fromValue(QDBusVariant(value));
    return message;
}

} // namespace modernime::fcitxbus
