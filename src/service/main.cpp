#include "service/service.h"

#include "contracts/logging.h"
#include "contracts/xdg.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>

#include <sys/stat.h>

int main(int argc, char **argv) {
    ::umask(0077);
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("modern-ime-service"));
    app.setApplicationVersion(QStringLiteral(MODERN_IME_VERSION));
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);
    if (!modernime::ensureXdgDirectories(modernime::xdgPaths())) {
        qCritical("Cannot prepare private Modern IME directories");
        return 1;
    }

    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.modernime.Service1"))) {
        modernime::logError("service", "unable to acquire org.modernime.Service1");
        return 1;
    }
    modernime::Service service;
    if (!bus.registerObject(QStringLiteral("/org/modernime/Service1"), &service,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)) {
        modernime::logError("service", "unable to register the service interface");
        return 1;
    }
    modernime::logInfo("service", "started");
    return app.exec();
}
