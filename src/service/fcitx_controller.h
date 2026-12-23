#pragma once

namespace modernime {

struct FcitxStatus {
    bool running = false;
    bool registered = false;
    bool group_available = false;
    bool in_group = false;
    bool active = false;
};

// Reads the current Fcitx group without starting another input method daemon.
FcitxStatus fcitxStatus();

// Appends Modern IME to the live group and checks the result before saving.
bool enableInCurrentGroup(bool protectLayout = false);

// Asks a running engine to apply the saved configuration.
void reloadEngine();

} // namespace modernime
