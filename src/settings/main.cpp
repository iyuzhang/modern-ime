#include "contracts/fcitx_layout.h"
#include "settings/settings_controller.h"
#include "settings/settings_language.h"
#include "settings/word_lookup.h"
#include "shared/gui_startup.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QPalette>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QTimer>

namespace {

bool needsFcitxInputModule(const QByteArray &configured) {
    if (qEnvironmentVariableIsSet("QT_IM_MODULES")) return false;
    // Use Fcitx for practice on GNOME, where the native Wayland input context
    // can be unavailable and the IBus bridge may keep a stale cursor position.
    if ((configured.isNull() || configured == "ibus") && modernime::gnomeWaylandSession()) return true;
    if (!configured.isNull() || qgetenv("XDG_SESSION_TYPE") != "x11" ||
        !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) return false;
    const auto platform = qgetenv("QT_QPA_PLATFORM");
    return platform.isEmpty() || platform == "xcb" || platform.startsWith("xcb:");
}

QSize sizeForScreen(QScreen *screen) {
    const QSize available = screen->availableGeometry().size();
    const QSize target(1120, 792);
    const QSize usable = (available - QSize(24, 56)).expandedTo(QSize(320, 240));
    return target.boundedTo(usable).boundedTo(available);
}

void applyPalette(QGuiApplication &app) {
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#11151e")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#f4f7ff")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#10141d")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#1a1d25")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#f4f7ff")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#293247")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#f4f7ff")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#5a8dee")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#9aa8c2")));
    app.setPalette(palette);
}

} // namespace

int main(int argc, char **argv) {
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Set up Modern IME in Fcitx 5 and try typing Chinese."));
    parser.addOption({QStringLiteral("smoke-test"), QStringLiteral("Load and render the settings window, then exit")});
    parser.addOption({QStringLiteral("smoke-test-model-installer"),
                      QStringLiteral("Test asynchronous model installation with an explicit offline fixture"),
                      QStringLiteral("fixture")});
    if (!modernime::prepareGui(argc, argv, parser, QStringLiteral("modern-ime-settings"))) return 1;

    // Scope the module choice to this application. Child processes must
    // still see the original session configuration.
    const auto previousModule = qgetenv("QT_IM_MODULE");
    const bool useFcitx = needsFcitxInputModule(previousModule) && qputenv("QT_IM_MODULE", "fcitx");
    QGuiApplication app(argc, argv);
    if (useFcitx) {
        if (previousModule.isNull()) qunsetenv("QT_IM_MODULE");
        else qputenv("QT_IM_MODULE", previousModule);
    }
    parser.process(app);
    modernime::SettingsLanguage language;
    app.setApplicationDisplayName(language.windowTitle());
    app.setDesktopFileName(QStringLiteral("modern-ime-settings"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/modern-ime.svg")));
    applyPalette(app);

    modernime::SettingsController controller;
    modernime::WordLookup lookup;
    bool qmlWarnings = false;
    QQuickView view;
    QObject::connect(view.engine(), &QQmlEngine::quit, &app, &QCoreApplication::quit);
    QObject::connect(view.engine(), &QQmlEngine::warnings, &view, [&] { qmlWarnings = true; });
    QObject::connect(&language, &modernime::SettingsLanguage::changed, &view, [&] {
        app.setApplicationDisplayName(language.windowTitle());
        view.setTitle(app.applicationDisplayName());
        view.engine()->retranslate();
        controller.retranslate();
    });
    view.setTitle(app.applicationDisplayName());
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    const QSize initialSize = sizeForScreen(view.screen());
    view.setMinimumSize(QSize(620, 360).boundedTo(initialSize));
    view.resize(initialSize);
    view.rootContext()->setContextProperty(QStringLiteral("settings"), &controller);
    view.rootContext()->setContextProperty(QStringLiteral("uiLanguage"), &language);
    view.rootContext()->setContextProperty(QStringLiteral("wordLookup"), &lookup);
    view.setSource(QUrl(QStringLiteral(MODERN_IME_QML_URL)));
    if (view.status() == QQuickView::Error || !view.rootObject()) return 2;
    view.show();

    if (parser.isSet(QStringLiteral("smoke-test-model-installer"))) {
        QObject::connect(&controller, &modernime::SettingsController::voiceModelInstallFinished, &app, [&](bool ok) {
            app.exit(!ok ? 5 : (qmlWarnings ? 3 : 0));
        });
        if (!controller.testModelInstaller(parser.value(QStringLiteral("smoke-test-model-installer")))) return 4;
        QTimer::singleShot(3'000, &app, [&] { app.exit(5); });
    } else if (parser.isSet(QStringLiteral("smoke-test"))) {
        QTimer::singleShot(50, &app, [&] {
            const auto delta = view.size() - initialSize;
            const bool sized = qAbs(delta.width()) <= 1 && qAbs(delta.height()) <= 1 &&
                               view.rootObject()->size().toSize() == view.size();
            app.exit(view.isVisible() && sized && !qmlWarnings && !controller.voiceModelInstallRunning() ? 0 : 3);
        });
    }
    return app.exec();
}
