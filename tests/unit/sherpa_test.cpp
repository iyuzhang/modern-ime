#include "voice-worker/sherpa_api.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

namespace modernime {

struct SherpaOnnxOnlineStream {
    mutable int frames = 0;
    mutable int decoded = 0;
    mutable std::string calls;
};

} // namespace modernime

using namespace modernime;

TEST_CASE("sherpaApi_rejectsIncompatibleLayoutsBeforeResolvingAnyRecognizerFunctions") {
    SherpaApi api;
    QString error;
    REQUIRE_FALSE(api.load(QStringLiteral(WRONG_RUNTIME_PATH), &error));
    REQUIRE(error.contains(QString::fromLatin1(kSherpaVersion)));
    CHECK_FALSE(api.ready());
    CHECK_FALSE(api.createRecognizer);
}

TEST_CASE("finishStream_coversEveryFinalZipformerChunkOffsetWithoutRecordingMoreSpeech") {
    SherpaApi api;
    api.acceptWaveform = [](const SherpaOnnxOnlineStream *stream, int32_t rate, const float *samples, int32_t count) {
        REQUIRE(rate == 16'000);
        REQUIRE(count == 8'000);
        CHECK(std::all_of(samples, samples + count, [](float sample) { return sample == 0.0F; }));
        stream->calls += 'P';
        stream->frames += count / 160;
    };
    api.inputFinished = [](const SherpaOnnxOnlineStream *stream) { stream->calls += 'F'; };
    api.isReady = [](const SherpaOnnxOnlineRecognizer *, const SherpaOnnxOnlineStream *stream) -> int32_t {
        return stream->frames - stream->decoded > 45;
    };
    api.decode = [](const SherpaOnnxOnlineRecognizer *, const SherpaOnnxOnlineStream *stream) {
        stream->calls += 'D';
        stream->decoded += 32;
    };
    for (int frames = 1; frames <= 45; ++frames) {
        CAPTURE(frames);
        SherpaOnnxOnlineStream stream;
        stream.frames = frames;
        api.finishStream(nullptr, &stream, 16'000);
        CHECK(stream.calls.starts_with("PFD"));
        CHECK(stream.decoded >= frames);
        CHECK_FALSE(api.isReady(nullptr, &stream));
    }
}
