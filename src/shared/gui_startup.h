#pragma once

#include <QCommandLineParser>
#include <QCoreApplication>

#include <cstdio>
#include <string_view>

namespace modernime {

// Checks for explicit Qt platform options as well as desktop session variables.
inline bool shouldStartGui(int argc, char **argv) {
    if (argc == 2) {
        const std::string_view option = argv[1];
        if (option == "--version" || option == "-v" || option == "--help" || option == "-h" ||
            option == "--help-all") return false;
    }
    for (const auto *name : {"DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "QT_QPA_PLATFORM"}) {
        if (!qEnvironmentVariableIsEmpty(name)) return true;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "-platform" || option.starts_with("-platform=") ||
            option == "-display" || option.starts_with("-display=")) return true;
    }
    return false;
}

// Handles informational options before Qt tries to connect to a display.
inline bool prepareGui(int &argc, char **argv, QCommandLineParser &parser, const QString &name) {
    QCoreApplication::setApplicationName(name);
    QCoreApplication::setApplicationVersion(QStringLiteral(MODERN_IME_VERSION));
    parser.addHelpOption();
    parser.addVersionOption();
    if (shouldStartGui(argc, argv)) return true;
    QCoreApplication app(argc, argv);
    parser.process(app);
    // Keep command-line diagnostics visible when the desktop redirects Qt logs.
    std::fprintf(stderr, "%s requires a graphical session. Run it from your desktop or use --help.\n", argv[0]);
    return false;
}

} // namespace modernime
