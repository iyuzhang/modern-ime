#pragma once

#include <algorithm>
#include <cstddef>
#include <span>

namespace modernime {

// Limits digital silence at the start of one stream without clipping quiet sounds.
class RecognitionInput final {
public:
    explicit RecognitionInput(size_t sampleRate) : remaining_(sampleRate / 5) {}

    std::span<const float> accept(std::span<const float> samples) {
        if (started_) return samples;
        const auto first = std::find_if(samples.begin(), samples.end(), [](float sample) { return sample != 0.0F; });
        const auto silent = static_cast<size_t>(first - samples.begin());
        const auto keep = std::min(remaining_, silent);
        remaining_ -= keep;
        started_ = first != samples.end();
        return samples.subspan(silent - keep);
    }

private:
    size_t remaining_;
    bool started_ = false;
};

} // namespace modernime
