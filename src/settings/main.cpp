#include "contracts/fcitx_layout.h"
#include "settings/classic_colors.h"
#include "settings/gnome_login.h"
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
#include <QQuickStyle>
#include <QQuickView>
#include <QScreen>
#include <QTimer>

namespace {

bool needsFcitxInputModule(const QByteArray &configured, const QByteArray &modules) {
    // GNOME can expose only gnome-shell as the active input context. The
    // practice switch requires a context belonging to this settings window.
    if (modernime::gnomeWaylandSession()) {
        return (configured.isNull() || configured == "ibus") &&
               (modules.isNull() || modules == "wayland;ibus");
    }
    if (!modules.isNull() || !configured.isNull() || qgetenv("XDG_SESSION_TYPE") != "x11" ||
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
    if (argc == 2 && std::string_view(argv[1]) == "--gnome-autostart") {
        QCoreApplication app(argc, argv);
        return modernime::gnomelogin::startAtLogin();
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Set up Modern IME in Fcitx 5 and try typing Chinese."));
    parser.addOption({QStringLiteral("smoke-test"), QStringLiteral("Load and render the settings window, then exit")});
    if (!modernime::prepareGui(argc, argv, parser, QStringLiteral("modern-ime-settings"))) return 1;

    // Scope the module choice to this application. Child processes must
    // still see the original session configuration.
    const auto previousModule = qgetenv("QT_IM_MODULE");
    const auto previousModules = qgetenv("QT_IM_MODULES");
    const bool useFcitx = needsFcitxInputModule(previousModule, previousModules);
    if (useFcitx) {
        qputenv("QT_IM_MODULE", "fcitx");
        if (!previousModules.isNull()) qputenv("QT_IM_MODULES", "fcitx;" + previousModules);
    }
    QGuiApplication app(argc, argv);
    if (useFcitx) {
        if (!previousModules.isNull()) qputenv("QT_IM_MODULES", previousModules);
        if (previousModule.isNull()) qunsetenv("QT_IM_MODULE");
        else qputenv("QT_IM_MODULE", previousModule);
    }
    parser.process(app);
    modernime::SettingsLanguage language;
    app.setApplicationDisplayName(language.windowTitle());
    app.setDesktopFileName(QStringLiteral("modern-ime-settings"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/modern-ime.svg")));
    applyPalette(app);
    // Keep the selected row readable in Qt's fallback folder picker.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) QQuickStyle::setStyle(QStringLiteral("Basic"));

    modernime::SettingsController controller(QStringLiteral(MODERN_IME_INSTALLER_DIRECTORY));
    modernime::WordLookup lookup;
    modernime::ClassicColors classicColors;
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
    view.rootContext()->setContextProperty(QStringLiteral("classicColors"), &classicColors);
    view.setSource(QUrl(QStringLiteral(MODERN_IME_QML_URL)));
    if (view.status() == QQuickView::Error || !view.rootObject()) return 2;
    view.show();

    if (parser.isSet(QStringLiteral("smoke-test"))) {
        QTimer::singleShot(50, &app, [&] {
            const auto delta = view.size() - initialSize;
            const bool sized = qAbs(delta.width()) <= 1 && qAbs(delta.height()) <= 1 &&
                               view.rootObject()->size().toSize() == view.size();
            app.exit(view.isVisible() && sized && !qmlWarnings && !controller.voiceModelInstallRunning() ? 0 : 3);
        });
    }
    return app.exec();
}
