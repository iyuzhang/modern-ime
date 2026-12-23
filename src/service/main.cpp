#include "service/service.h"

#include "contracts/logging.h"
#include "contracts/xdg.h"
#include "contracts/session_bus.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>

#include <sys/stat.h>

int main(int argc, char **argv) {
    ::umask(0077);
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("modern-ime-service"));
    app.setApplicationVersion(QStringLiteral(MODERN_IME_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Manage local preferences, dictionaries and dictation for Modern IME."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);
    if (!modernime::ensureXdgDirectories(modernime::xdgPaths())) {
        qCritical("Cannot prepare private Modern IME directories");
        return 1;
    }

    auto bus = QDBusConnection::sessionBus();
    if (!modernime::quitOnBusDisconnect(bus, app)) return 1;
    const auto name = QStringLiteral("org.modernime.Service1");
    if (bus.interface()->isServiceRegistered(name).value()) return 1;

    // Do not announce readiness until clients can call the exported methods
    // and the service has subscribed to its session and worker signals.
    modernime::Service service;
    if (!bus.registerObject(QStringLiteral("/org/modernime/Service1"), &service,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals) ||
        !bus.registerService(name)) {
        modernime::logError("service", "unable to register the service interface");
        return 1;
    }
    modernime::logInfo("service", "started");
    return app.exec();
}
