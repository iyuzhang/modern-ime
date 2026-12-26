#include "voice-worker/voice_worker.h"
#include "contracts/session_bus.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusServiceWatcher>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("modern-ime-voice-worker"));
    app.setApplicationVersion(QStringLiteral(MODERN_IME_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Run the offline speech recognizer for the Modern IME service."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("source"), QStringLiteral("PipeWire source name"), QStringLiteral("source")});
    parser.addOption({QStringLiteral("model"), QStringLiteral("Installed local model identifier"), QStringLiteral("model")});
    parser.process(app);

    auto bus = QDBusConnection::sessionBus();
    if (!modernime::quitOnBusDisconnect(bus, app)) return 1;
    const auto service = QStringLiteral("org.modernime.Service1");
    QDBusServiceWatcher watcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange);
    QObject::connect(&watcher, &QDBusServiceWatcher::serviceOwnerChanged, &app, &QCoreApplication::quit);
    const auto owner = bus.interface()->serviceOwner(service);
    if (!owner.isValid() || owner.value().isEmpty()) return 1;

    modernime::VoiceWorker worker(parser.value(QStringLiteral("source")), parser.value(QStringLiteral("model")), owner.value());
    if (!bus.registerObject(QStringLiteral("/org/modernime/VoiceWorker1"), &worker, QDBusConnection::ExportAllSlots) ||
        !bus.registerService(QStringLiteral("org.modernime.VoiceWorker1"))) return 1;
    return app.exec();
}
