#pragma once

#include <cstdint>

namespace modernime {

enum class SilentCaptureAction { None, Reconnect, Fail };

// Distinguishes digital zeroes from quiet audio without retaining samples.
bool isDigitallySilentCapture(uint64_t frames, float peak, uint64_t minimumFrames = 1'600);

// Allows a noise gate to open before retrying a possible stalled transport.
class SilentCaptureMonitor final {
public:
    SilentCaptureAction observe(uint64_t frames, float peak);
    bool silentAtStop(uint64_t frames, float peak) const;
    void reset();
    bool recoveryAttempted() const;

private:
    bool recovery_attempted_ = false;
};

} // namespace modernime
