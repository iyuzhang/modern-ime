#pragma once

namespace modernime::gnomelogin {

enum class State { Unavailable, Off, Enabled, Paused, External, Conflict };

State state();
bool setEnabled(bool enabled);
int startAtLogin();

} // namespace modernime::gnomelogin
