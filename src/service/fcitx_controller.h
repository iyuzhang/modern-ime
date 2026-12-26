#pragma once

#include <QJsonObject>

namespace modernime {

struct FcitxStatus {
    bool running = false;
    bool registered = false;
    bool group_available = false;
    bool in_group = false;
    bool active = false;
    QJsonObject preference;
};

// Reads the current Fcitx group without starting another input method daemon.
FcitxStatus fcitxStatus();

// Asks the plugin to join the current group and verifies the live result.
bool enableInCurrentGroup(bool protectLayout = false);

// Changes the current group's preferred method only if the last displayed choice is still current.
bool changeFcitxPreference(const QString &owner, const QString &group, const QString &expected,
                           const QString &target, bool protectLayout);

// Asks a running engine to apply the saved configuration.
void reloadEngine();

} // namespace modernime
