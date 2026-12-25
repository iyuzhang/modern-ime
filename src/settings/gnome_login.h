#pragma once

namespace modernime::gnomelogin {

enum class State { Off, Enabled, External, Conflict };

bool available();
State state();
bool setEnabled(bool enabled);
int startAtLogin();

} // namespace modernime::gnomelogin
