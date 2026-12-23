#include "contracts/contracts.h"
#include "settings/settings_controller.h"

#include <QGuiApplication>
#include <QTimer>

using modernime::SettingsController;

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    if (app.arguments().size() != 2) return 1;
    const auto small = QString::fromLatin1(modernime::kSmallVoiceModel);
    SettingsController localOnly(QString{});
    if (localOnly.downloadsEnabled() || localOnly.voiceDownloadsEnabled() || !localOnly.voiceModels().isEmpty() ||
        localOnly.installDictionary(QStringLiteral("zhwiki")) || localOnly.installVoiceModel(small)) {
        return 2;
    }

    SettingsController controller(app.arguments().at(1));
    if (!controller.downloadsEnabled() || controller.installVoiceModel(QStringLiteral("unlisted"))) return 3;
    if (!controller.voiceDownloadsEnabled()) {
        return controller.voiceModels().isEmpty() && !controller.installVoiceModel(small) ? 0 : 4;
    }
    if (controller.voiceModels().size() != 2) return 5;

    QObject::connect(&controller, &SettingsController::voiceModelInstallFinished, &app, [&](bool ok) {
        app.exit(ok && !controller.voiceModelInstallRunning() ? 0 : 6);
    });
    if (!controller.installVoiceModel(small) || !controller.voiceModelInstallRunning()) return 7;
    if (controller.installVoiceModel(small)) return 8;
    QTimer::singleShot(3'000, &app, [&] { app.exit(9); });
    return app.exec();
}
