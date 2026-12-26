#include "voice-worker/recognition_input.h"
#include "voice-worker/sherpa_api.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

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

TEST_CASE("recognitionInput_capsOnlyTheLeadingDigitalSilenceAcrossChunks") {
    for (size_t rate : {8'000u, 16'000u, 48'000u}) {
        const size_t limit = rate / 5;
        for (size_t leading : {limit - 1, limit, limit + 1, 3 * limit}) {
            CAPTURE(rate, leading);
            RecognitionInput input(rate);
            std::vector<float> samples(leading, 0.0F);
            samples.insert(samples.end(), {-1e-12F, 0.0F, 0.1F});
            samples.resize(samples.size() + 2 * limit, 0.0F);
            std::vector<float> accepted;
            const std::span<const float> audio(samples);
            for (size_t offset = 0; offset < audio.size(); offset += 3'200) {
                const auto block = audio.subspan(offset, std::min<size_t>(3'200, audio.size() - offset));
                const auto chunk = input.accept(block);
                accepted.insert(accepted.end(), chunk.begin(), chunk.end());
            }
            const size_t skipped = leading - std::min(leading, limit);
            REQUIRE(std::ranges::equal(accepted, audio.subspan(skipped)));
        }
    }
}

TEST_CASE("recognitionInput_preservesPausesAfterEvenOneQuietSample") {
    RecognitionInput input(16'000);
    const std::vector<float> silence(16'000, 0.0F);
    const float first = 1e-12F;
    CHECK(input.accept({}).empty());
    CHECK(input.accept({&first, 1}).size() == 1);
    CHECK(input.accept(silence).size() == silence.size());
    input = RecognitionInput(16'000);
    CHECK(input.accept(silence).size() == 3'200);
    CHECK(input.accept(silence).empty());
    CHECK(input.accept({&first, 1}).size() == 1);
    CHECK(input.accept(silence).size() == silence.size());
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
