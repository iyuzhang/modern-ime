#include "contracts/contracts.h"
#include "contracts/hotkeys.h"
#include "contracts/audio_health.h"
#include "shared/panel_text.h"
#include "contracts/voice_model.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>
TEST_CASE("candidate snapshot serialization is versioned and round trips") {
    modernime::CandidateSnapshot input;
    input.producer_id = "engine-instance-a";
    input.sequence = 42;
    input.action_revision = 40;
    input.preedit = "nihao";
    input.digit_hint = "数字直输";
    input.candidates = {{"你好", "拼音", false, false}, {"nihao", "原文", false, true}};
    input.visible = true;
    const auto parsed = modernime::parseCandidateSnapshot(modernime::serialize(input));
    REQUIRE(parsed);
    REQUIRE(parsed->producer_id == "engine-instance-a");
    REQUIRE(parsed->sequence == 42);
    REQUIRE(parsed->action_revision == 40);
    REQUIRE(parsed->digit_hint == "数字直输");
    REQUIRE(parsed->candidates.at(0).text == "你好");
    REQUIRE(parsed->visible);
}

TEST_CASE("candidate snapshots without an action revision still render") {
    const auto parsed = modernime::parseCandidateSnapshot(R"({"protocol_version":1,"visible":true,"preedit":"nihao"})");
    REQUIRE(parsed);
    REQUIRE(parsed->visible);
    REQUIRE(parsed->preedit == "nihao");
    REQUIRE(parsed->action_revision == 0);
    REQUIRE(parsed->digit_hint.empty());
}
TEST_CASE("config validation clamps unsafe visual values") { auto parsed = modernime::parseConfigSnapshot("{\"protocol_version\":1,\"candidate_count\":99,\"font_size\":1,\"corner_radius\":90,\"opacity\":1}"); REQUIRE(parsed); REQUIRE(parsed->candidate_count == 9); REQUIRE(parsed->font_size == 12); REQUIRE(parsed->corner_radius == 32); REQUIRE(parsed->opacity == 65); }
TEST_CASE("voice defaults require an explicit microphone and select the large Mandarin model") {
    const auto parsed = modernime::parseConfigSnapshot(R"({"protocol_version":1})");
    REQUIRE(parsed);
    CHECK(parsed->microphone.empty());
    CHECK(parsed->voice_hold_auto_commit);
    CHECK_FALSE(parsed->voice_auto_commit);
    CHECK(parsed->model_id == "wenetspeech-zipformer-large");
}
TEST_CASE("voice confirmation preferences round trip independently for each trigger") {
    modernime::ConfigSnapshot input;
    input.voice_auto_commit = true;
    input.voice_hold_auto_commit = false;
    const auto parsed = modernime::parseConfigSnapshot(modernime::serialize(input));
    REQUIRE(parsed);
    CHECK(parsed->voice_auto_commit);
    CHECK_FALSE(parsed->voice_hold_auto_commit);
}
TEST_CASE("input strategy defaults to automatic mixed input and round trips") {
    modernime::ConfigSnapshot input;
    REQUIRE(input.input_mode == modernime::InputMode::Auto);
    REQUIRE(input.control_mode_toggle);
    REQUIRE(input.mode_toggle_hotkey == "Control+Alt+space");
    input.input_mode = modernime::InputMode::Chinese;
    input.control_mode_toggle = false;
    input.mode_toggle_hotkey = "Control+Shift+m";
    auto parsed = modernime::parseConfigSnapshot(modernime::serialize(input));
    REQUIRE(parsed);
    REQUIRE(parsed->input_mode == modernime::InputMode::Chinese);
    REQUIRE_FALSE(parsed->control_mode_toggle);
    REQUIRE(parsed->mode_toggle_hotkey == "Control+Shift+m");
    parsed = modernime::parseConfigSnapshot("{\"protocol_version\":1,\"chinese_mode\":false}");
    REQUIRE(parsed);
    REQUIRE(parsed->input_mode == modernime::InputMode::English);
    parsed = modernime::parseConfigSnapshot("{\"protocol_version\":1,\"shift_mode_toggle\":false}");
    REQUIRE(parsed);
    REQUIRE_FALSE(parsed->control_mode_toggle);
    REQUIRE(parsed->mode_toggle_hotkey == "Control+Alt+space");
}
TEST_CASE("candidate themes round trip and unknown themes retain the current default") {
    const std::vector<modernime::CandidateTheme> themes{
        modernime::CandidateTheme::Starlight,
        modernime::CandidateTheme::Sakura,
        modernime::CandidateTheme::Matcha,
        modernime::CandidateTheme::Lavender,
        modernime::CandidateTheme::PeachSoda,
        modernime::CandidateTheme::MoonRabbit,
        modernime::CandidateTheme::MintCat,
        modernime::CandidateTheme::BerryBear,
        modernime::CandidateTheme::CyberNeon,
        modernime::CandidateTheme::SunsetGlow,
        modernime::CandidateTheme::ObsidianGold,
        modernime::CandidateTheme::CrystalSky,
    };
    for (const auto theme : themes) {
        modernime::ConfigSnapshot input;
        input.theme = theme;
        const auto saved = modernime::parseConfigSnapshot(modernime::serialize(input));
        REQUIRE(saved);
        REQUIRE(saved->theme == theme);
    }
    for (const auto style : {modernime::AnimationStyle::Pop, modernime::AnimationStyle::Soft, modernime::AnimationStyle::Off}) {
        modernime::ConfigSnapshot input;
        input.animation_style = style;
        const auto saved = modernime::parseConfigSnapshot(modernime::serialize(input));
        REQUIRE(saved);
        REQUIRE(saved->animation_style == style);
    }
    const auto unknown = modernime::parseConfigSnapshot("{\"protocol_version\":1,\"theme\":\"not-a-theme\",\"animation_style\":\"invalid\"}");
    REQUIRE(unknown);
    REQUIRE(unknown->theme == modernime::CandidateTheme::Midnight);
    REQUIRE(unknown->animation_style == modernime::AnimationStyle::Pop);
}
TEST_CASE("hotkey configuration round trips with portable Fcitx names") { modernime::ConfigSnapshot input; input.voice_hotkey = "Control+F8"; input.cancel_hotkey = "Control+Escape"; input.next_page_hotkey = "bracketright"; const auto parsed = modernime::parseConfigSnapshot(modernime::serialize(input)); REQUIRE(parsed); REQUIRE(parsed->voice_hotkey == "Control+F8"); REQUIRE(parsed->cancel_hotkey == "Control+Escape"); REQUIRE(parsed->next_page_hotkey == "bracketright"); }
TEST_CASE("voice error round trips with a stable error code") { modernime::VoiceEvent input; input.session_id = "voice-1"; input.state = modernime::VoiceState::Error; input.error = modernime::ErrorCode::ModelMissing; const auto parsed = modernime::parseVoiceEvent(modernime::serialize(input)); REQUIRE(parsed); REQUIRE(parsed->error == modernime::ErrorCode::ModelMissing); }
TEST_CASE("recognizer empty output is distinct from missing speech") { modernime::VoiceEvent input; input.session_id = "voice-rare-word"; input.state = modernime::VoiceState::Error; input.error = modernime::ErrorCode::RecognizerNoResult; const auto parsed = modernime::parseVoiceEvent(modernime::serialize(input)); REQUIRE(parsed); REQUIRE(parsed->error == modernime::ErrorCode::RecognizerNoResult); }
TEST_CASE("digitally silent audio retries once before reporting a broken stream") {
    modernime::SilentCaptureMonitor monitor;
    REQUIRE_FALSE(monitor.silentAtStop(7'999, 0.0F));
    REQUIRE(monitor.silentAtStop(8'000, 0.0F));
    REQUIRE(monitor.observe(39'999, 0.0F) == modernime::SilentCaptureAction::None);
    REQUIRE(monitor.observe(40'000, 0.001F) == modernime::SilentCaptureAction::None);
    REQUIRE(monitor.observe(40'000, 0.0F) == modernime::SilentCaptureAction::Reconnect);
    REQUIRE(monitor.recoveryAttempted());
    REQUIRE(monitor.silentAtStop(1, 0.0F));
    REQUIRE_FALSE(monitor.silentAtStop(40'000, 0.001F));
    REQUIRE(monitor.observe(39'999, 0.0F) == modernime::SilentCaptureAction::None);
    REQUIRE(monitor.observe(40'000, 0.0F) == modernime::SilentCaptureAction::Fail);
    monitor.reset();
    REQUIRE_FALSE(monitor.recoveryAttempted());
    REQUIRE(modernime::isDigitallySilentCapture(1'600, 0.0F));
    REQUIRE_FALSE(modernime::isDigitallySilentCapture(1'599, 0.0F));
}
TEST_CASE("silent audio device error round trips with a stable error code") {
    modernime::VoiceEvent input;
    input.session_id = "voice-silent-device";
    input.state = modernime::VoiceState::Error;
    input.error = modernime::ErrorCode::AudioStreamSilent;
    const auto parsed = modernime::parseVoiceEvent(modernime::serialize(input));
    REQUIRE(parsed);
    REQUIRE(parsed->error == modernime::ErrorCode::AudioStreamSilent);
}
TEST_CASE("final voice transcripts always have a clean sentence boundary") {
    REQUIRE(modernime::finalizeVoiceTranscript("  今天天气不错  ") == "今天天气不错。");
    REQUIRE(modernime::finalizeVoiceTranscript("你好 ，世界！") == "你好，世界！");
    REQUIRE(modernime::finalizeVoiceTranscript("这是一句未完成的话，") == "这是一句未完成的话。");
    REQUIRE(modernime::finalizeVoiceTranscript("hello world") == "hello world.");
    REQUIRE(modernime::finalizeVoiceTranscript("已经有问号？") == "已经有问号？");
    REQUIRE(modernime::finalizeVoiceTranscript("   ").empty());
}
TEST_CASE("Punctuation restoration only inserts marks and keeps the entire recognition result") {
    const auto accepted = modernime::applyVoicePunctuation("今天跑步明天开会", "今天跑步 ，明天开会！");
    CHECK_FALSE(accepted.fallback);
    CHECK(accepted.text == "今天跑步，明天开会！");
    const auto mixed = modernime::applyVoicePunctuation("先运行 git status", "先运行， git status");
    CHECK_FALSE(mixed.fallback);
    CHECK(mixed.text == "先运行， git status。");

    for (const auto candidate : {"请保留，前后两句。", "请保留前后两句话。", "请保留前后两句和版本314。",
                                 "请保留后前两句和版本3.14。", "请保留前后两句和版本3.14和版本3.14。", " ", ""}) {
        CAPTURE(candidate);
        const auto checked = modernime::applyVoicePunctuation("请保留前后两句和版本3.14", candidate);
        CHECK(checked.fallback);
        CHECK(checked.text == "请保留前后两句和版本3.14。");
    }
    CHECK(modernime::applyVoicePunctuation("git status", "gitstatus.").fallback);
    CHECK(modernime::applyVoicePunctuation("C++", "C.").fallback);
    CHECK(modernime::applyVoicePunctuation("", "你好").text.empty());
}

TEST_CASE("live voice previews keep internal punctuation without an unstable sentence ending") {
    REQUIRE(modernime::previewVoiceTranscript("今天天气不错，我们下午三点开会。") == "今天天气不错，我们下午三点开会");
    REQUIRE(modernime::previewVoiceTranscript("你好 ，世界！") == "你好，世界");
    REQUIRE(modernime::previewVoiceTranscript("hello, world.") == "hello, world");
    REQUIRE(modernime::previewVoiceTranscript("   ").empty());
}
TEST_CASE("unknown protocol is rejected") { REQUIRE_FALSE(modernime::parseVoiceEvent("{\"protocol_version\":7}")); }
TEST_CASE("voice model manifests resolve only local declared files") {
    REQUIRE(modernime::isValidVoiceModelId(QStringLiteral("sherpa-onnx-model_1.0")));
    REQUIRE_FALSE(modernime::isValidVoiceModelId(QStringLiteral("../outside")));
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    for (const auto &name : {"encoder.onnx", "decoder.onnx", "joiner.onnx", "tokens.txt"}) {
        QFile file(QDir(directory.path()).filePath(QString::fromLatin1(name)));
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write("fixture") == 7);
    }
    QFile manifest(QDir(directory.path()).filePath(QStringLiteral("model.json")));
    REQUIRE(manifest.open(QIODevice::WriteOnly));
    const QByteArray valid = R"({"format":"modern-ime-model","id":"test-zh","kind":"transducer","modeling_unit":"cjkchar","supports_hotwords":true,"files":{"encoder":"encoder.onnx","decoder":"decoder.onnx","joiner":"joiner.onnx","tokens":"tokens.txt"}})";
    REQUIRE(manifest.write(valid) == valid.size());
    manifest.close();
    QString error;
    const auto parsed = modernime::loadVoiceModelSpec(directory.path(), &error);
    REQUIRE(parsed);
    REQUIRE(parsed->supports_hotwords);
    REQUIRE(parsed->modeling_unit == QStringLiteral("cjkchar"));
    REQUIRE(parsed->license == QStringLiteral("UNKNOWN"));

    REQUIRE(manifest.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const QByteArray escaping = R"({"format":"modern-ime-model","id":"bad","kind":"transducer","files":{"encoder":"../encoder.onnx","decoder":"decoder.onnx","joiner":"joiner.onnx","tokens":"tokens.txt"}})";
    REQUIRE(manifest.write(escaping) == escaping.size());
    manifest.close();
    REQUIRE_FALSE(modernime::loadVoiceModelSpec(directory.path(), &error));
}
TEST_CASE("loadVoiceModelSpec_rejectsInvalidIdsAndFilesBeforeLoadingTheRuntime") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    QDir directory(root.path());
    REQUIRE(directory.mkdir(QStringLiteral("model")));
    REQUIRE(directory.cd(QStringLiteral("model")));
    const auto writeFile = [&](const QString &name, const QByteArray &contents) {
        QFile file(directory.filePath(name));
        REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        REQUIRE(file.write(contents) == contents.size());
    };
    QJsonObject files;
    for (const auto &name : {"encoder", "decoder", "joiner", "tokens"}) {
        const auto file = QString::fromLatin1(name);
        writeFile(file, "fixture");
        files.insert(file, file);
    }
    QJsonObject manifest{{"format", "modern-ime-model"}, {"id", "test-zh"}, {"kind", "transducer"}};
    const auto load = [&] {
        manifest.insert(QStringLiteral("files"), files);
        writeFile(QStringLiteral("model.json"), QJsonDocument(manifest).toJson());
        return modernime::loadVoiceModelSpec(directory.path());
    };
    REQUIRE(load());

    SECTION("all models must declare the local files") {
        manifest.remove(QStringLiteral("files"));
        writeFile(QStringLiteral("model.json"), QJsonDocument(manifest).toJson());
        CHECK_FALSE(modernime::loadVoiceModelSpec(directory.path()));
    }
    SECTION("unsafe identifiers") {
        for (const auto &id : {"../bad", "/bad", "test-zh\n", "a/b"}) {
            manifest.insert(QStringLiteral("id"), QString::fromLatin1(id));
            CHECK_FALSE(load());
        }
    }
    SECTION("unknown or mistyped options") {
        manifest.insert(QStringLiteral("modeling_unit"), "unknown");
        CHECK_FALSE(load());
        manifest.insert(QStringLiteral("modeling_unit"), 4);
        CHECK_FALSE(load());
        manifest.insert(QStringLiteral("modeling_unit"), "cjkchar");
        manifest.insert(QStringLiteral("supports_hotwords"), "true");
        CHECK_FALSE(load());
    }
    SECTION("missing or empty vocabulary") {
        for (const auto &unit : {"bpe", "cjkchar+bpe"}) {
            manifest.insert(QStringLiteral("modeling_unit"), QString::fromLatin1(unit));
            files.remove(QStringLiteral("bpe_vocab"));
            CHECK_FALSE(load());
            files.insert(QStringLiteral("bpe_vocab"), "bpe.vocab");
            writeFile(QStringLiteral("bpe.vocab"), {});
            CHECK_FALSE(load());
            writeFile(QStringLiteral("bpe.vocab"), "tokens");
            CHECK(load());
        }
    }
    SECTION("broken data") {
        writeFile(QStringLiteral("encoder"), {});
        CHECK_FALSE(load());
    }
    SECTION("link outside model directory") {
        writeFile(QStringLiteral("../outside"), "not model data");
        REQUIRE(QFile::link(directory.filePath(QStringLiteral("../outside")), directory.filePath(QStringLiteral("link"))));
        files.insert(QStringLiteral("encoder"), "link");
        CHECK_FALSE(load());
    }
    SECTION("external manifest") {
        const auto manifestPath = directory.filePath(QStringLiteral("model.json"));
        const auto externalPath = directory.filePath(QStringLiteral("../outside"));
        REQUIRE(QFile::rename(manifestPath, externalPath));
        REQUIRE(QFile::link(externalPath, manifestPath));
        CHECK_FALSE(modernime::loadVoiceModelSpec(directory.path()));
    }
}

TEST_CASE("voice hotwords prefer curated and repeated multi-character lexemes") {
    modernime::Lexeme learned;
    learned.output = "的";
    learned.kind = "learned";
    REQUIRE_FALSE(modernime::voiceHotwordForLexeme(learned));
    learned.output = "你好";
    learned.select_count = 1;
    REQUIRE_FALSE(modernime::voiceHotwordForLexeme(learned));
    learned.select_count = 2;
    const auto repeated = modernime::voiceHotwordForLexeme(learned);
    REQUIRE(repeated);
    REQUIRE(repeated->score == 0.0F);
    learned.negative_count = 1;
    REQUIRE_FALSE(modernime::voiceHotwordForLexeme(learned));
    learned.negative_count = 0;
    learned.output = "巴拉拉";
    learned.select_count = 1;
    learned.base_weight = 0.0;
    REQUIRE_FALSE(modernime::voiceHotwordForLexeme(learned));
    learned.base_weight = 1.0;
    REQUIRE(modernime::voiceHotwordForLexeme(learned));
    modernime::Lexeme pinned;
    pinned.output = "周望君";
    pinned.kind = "manual";
    pinned.pinned = true;
    const auto curated = modernime::voiceHotwordForLexeme(pinned);
    REQUIRE(curated);
    REQUIRE(curated->score == 3.0F);
    pinned.output = "bad:100";
    REQUIRE_FALSE(modernime::voiceHotwordForLexeme(pinned));
}

TEST_CASE("learnedLexemeEffectiveScore_appliesProbationDecayCapAndFreshComposeBoost") {
    constexpr int64_t kNow = 1'800'000'000;
    modernime::Lexeme entry;
    entry.kind = "learned";
    entry.reading = "denglu";
    entry.output = "登陆";
    entry.select_count = 1;
    entry.last_selected_at = kNow;

    CHECK(modernime::isLearnedLexemeProbation(entry, kNow));
    CHECK_FALSE(modernime::isLearnedLexemePromoted(entry, kNow));

    entry.select_count = 2;
    CHECK(modernime::isLearnedLexemePromoted(entry, kNow));
    CHECK_FALSE(modernime::isLearnedLexemePromoted(entry, kNow + 30 * 86400));
    CHECK(modernime::isLearnedLexemeProbation(entry, kNow + 30 * 86400));
    CHECK_FALSE(modernime::isLearnedLexemeProbation(entry, kNow + 90 * 86400));

    entry.select_count = 100;
    entry.negative_count = 3;
    CHECK(modernime::isLearnedLexemePromoted(entry, kNow));
    entry.negative_count = 4;
    CHECK_FALSE(modernime::isLearnedLexemePromoted(entry, kNow));
    CHECK_FALSE(modernime::isLearnedLexemeProbation(entry, kNow));

    modernime::Lexeme composed;
    composed.kind = "learned";
    composed.reading = "miaokongchumoban";
    composed.output = "妙控触摸板";
    composed.select_count = 1;
    composed.base_weight = 1.0;
    composed.last_selected_at = kNow;
    CHECK(modernime::isLearnedLexemePromoted(composed, kNow));
    CHECK_FALSE(modernime::isLearnedLexemePromoted(composed, kNow + 48 * 3600));
    CHECK(modernime::isLearnedLexemeProbation(composed, kNow + 48 * 3600));
    composed.negative_count = 1;
    CHECK_FALSE(modernime::isLearnedLexemePromoted(composed, kNow));
}

TEST_CASE("restoreInvalidHotkeys_keepsNormalKeysAndValidCustomBindings") {
    modernime::ConfigSnapshot config;
    REQUIRE_FALSE(modernime::restoreInvalidHotkeys(config));
    config.voice_hotkey = "Shift+F8";
    config.traditional_toggle_hotkey = "Control+Shift+B";
    config.next_page_hotkey = "bracketright";
    config.commit_raw_hotkey = "KP_Enter";
    REQUIRE_FALSE(modernime::restoreInvalidHotkeys(config));
    config.voice_hotkey = "BackSpace";
    config.previous_page_hotkey = "Shift+x";
    config.cancel_hotkey = "space";
    config.next_candidate_hotkey = "3";
    REQUIRE(modernime::restoreInvalidHotkeys(config));
    REQUIRE(config.voice_hotkey == "F8");
    REQUIRE(config.traditional_toggle_hotkey == "Control+Shift+B");
    REQUIRE(config.next_page_hotkey == "bracketright");
    REQUIRE(config.commit_raw_hotkey == "KP_Enter");
    REQUIRE(config.previous_page_hotkey == "Page_Up");
    REQUIRE(config.cancel_hotkey == "Escape");
    REQUIRE(config.next_candidate_hotkey == "Right");
    REQUIRE_FALSE(modernime::restoreInvalidHotkeys(config));
}

TEST_CASE("restoreInvalidHotkeys_protectsEditingAndForgetActions") {
    for (const auto *binding : {"Control+Left", "Control+Right", "Control+BackSpace", "Home", "End",
                                "Delete", "Control+Delete", "Control+Shift+2", "Control+Shift+at"}) {
        CAPTURE(binding);
        modernime::ConfigSnapshot config;
        config.next_candidate_hotkey = binding;
        REQUIRE(modernime::restoreInvalidHotkeys(config));
        REQUIRE(config.next_candidate_hotkey == "Right");
    }
    modernime::ConfigSnapshot config;
    config.next_candidate_hotkey = "Control+Alt+Left";
    config.previous_candidate_hotkey = "Control+j";
    config.commit_raw_hotkey = "Control+Shift+Return";
    CHECK_FALSE(modernime::restoreInvalidHotkeys(config));
    CHECK(modernime::hotkeyIdentity("Control+Shift+Tab") != modernime::hotkeyIdentity("Control+Tab"));
    CHECK(modernime::hotkeyIdentity("Control+Shift+K") == modernime::hotkeyIdentity("Control+Shift+k"));
}

TEST_CASE("voiceReviewPage_preservesEveryGraphemeAndClampsNavigation") {
    using namespace modernime;
    const auto first = std::string(23, 'a') + "e\u0301";
    const auto second = std::string(23, 'b') + "👩‍💻";
    const auto transcript = first + second + "最后一段。";
    const auto start = voiceReviewPage(transcript, 0, true);
    CHECK(start.page == 1);
    CHECK(start.pages == 3);
    CHECK(start.text == first);
    CHECK(voiceReviewPage(transcript, 2, true).text == second);
    const auto end = voiceReviewPage(transcript, 42, true);
    CHECK(end.page == 3);
    CHECK(end.text == "最后一段。");
    const auto wide = voiceReviewPage(transcript, 1, false);
    CHECK(wide.text == first + second);
    CHECK(wide.pages == 2);
    CHECK(voiceReviewPage(first, 1, true).pages == 1);
    CHECK(voiceReviewPage("", 1, true).text.empty());
}

TEST_CASE("voiceReviewPage_keepsMeasurementsTogetherAtALineBreak") {
    using namespace modernime;
    const auto start = std::string(22, 'x') + " ";
    const auto transcript = start + "3.5公里。";
    CHECK(voiceReviewPage(transcript, 1, true).text == start);
    CHECK(voiceReviewPage(transcript, 2, true).text == "3.5公里。");
}

TEST_CASE("voiceControlHint_describesTheConfiguredShortcutsInBothPanels") {
    using namespace modernime;
    ConfigSnapshot config;
    PanelText text;
    CHECK(text.voiceControlHint(VoiceState::Review, config) == "Enter 提交  Esc 取消");
    CHECK(text.voiceControlHint(VoiceState::Review, config, 1, 3) == "1/3  PgUp/PgDn 翻页  Enter 提交  Esc 取消");
    CHECK(text.voiceControlHint(VoiceState::Listening, config) == "松开 F8 结束  Esc 取消");
    config.voice_trigger = VoiceTriggerMode::Toggle;
    config.voice_hotkey = "Control+Shift+k";
    config.commit_raw_hotkey = "Control+Return";
    config.cancel_hotkey = "Alt+Escape";
    CHECK(hotkeyLabel(config.voice_hotkey, " + ") == "Ctrl + Shift + K");
    CHECK(hotkeyLabel("Control+period") == "Ctrl+.");
    CHECK(hotkeyLabel("Shift+Page_Down") == "Shift+PgDn");
    CHECK(hotkeyLabel("bracketleft") == "[");
    CHECK(text.voiceControlHint(VoiceState::Review, config) == "Ctrl+Enter 提交  Alt+Esc 取消");
    CHECK(text.voiceControlHint(VoiceState::Listening, config) == "再按 Ctrl+Shift+K 结束  Alt+Esc 取消");
    CHECK(text.voiceControlHint(VoiceState::Finalizing, config) == "Alt+Esc 取消");
    config.voice_hotkey.clear();
    CHECK(text.voiceControlHint(VoiceState::Listening, config) == "Alt+Esc 取消");
}

TEST_CASE("restoreInvalidHotkeys_allowsDisablingGlobalActionsWithoutLosingCompositionKeys") {
    modernime::ConfigSnapshot input;
    input.voice_hotkey.clear();
    input.punctuation_toggle_hotkey.clear();
    input.traditional_toggle_hotkey.clear();
    auto config = modernime::parseConfigSnapshot(modernime::serialize(input));
    REQUIRE(config);
    REQUIRE_FALSE(modernime::restoreInvalidHotkeys(*config));
    CHECK(config->voice_hotkey.empty());
    CHECK(config->punctuation_toggle_hotkey.empty());
    CHECK(config->traditional_toggle_hotkey.empty());
    config->cancel_hotkey.clear();
    config->commit_raw_hotkey.clear();
    config->mode_toggle_hotkey.clear();
    REQUIRE(modernime::restoreInvalidHotkeys(*config));
    CHECK(config->cancel_hotkey == "Escape");
    CHECK(config->commit_raw_hotkey == "Return");
    CHECK(config->mode_toggle_hotkey == input.mode_toggle_hotkey);
    CHECK(config->voice_hotkey.empty());
    auto malformed = modernime::parseConfigSnapshot(R"({"protocol_version":1,"voice_hotkey":false})");
    REQUIRE(malformed);
    CHECK(malformed->voice_hotkey == "F8");
}

TEST_CASE("restoreInvalidHotkeys_resolvesNormalizedConflictsAndCascadingRepairs") {
    modernime::ConfigSnapshot config;
    config.cancel_hotkey = "Control+x";
    config.commit_raw_hotkey = "Control+X";
    config.previous_page_hotkey = "Escape";
    config.next_page_hotkey = "Page_Up";
    config.next_candidate_hotkey = "F7";
    REQUIRE(modernime::restoreInvalidHotkeys(config));
    REQUIRE(config.cancel_hotkey == "Escape");
    REQUIRE(config.commit_raw_hotkey == "Return");
    REQUIRE(config.previous_page_hotkey == "Page_Up");
    REQUIRE(config.next_page_hotkey == "Page_Down");
    REQUIRE(config.next_candidate_hotkey == "F7");
    REQUIRE_FALSE(modernime::restoreInvalidHotkeys(config));
}

TEST_CASE("parseConfigSnapshot_respectsLearningChoiceAndRejectsInvalidVersions") {
    const auto previous = modernime::parseConfigSnapshot(R"({"protocol_version":1})");
    REQUIRE(previous);
    REQUIRE(previous->learn_from_input);
    modernime::ConfigSnapshot paused;
    paused.learn_from_input = false;
    const auto saved = modernime::parseConfigSnapshot(modernime::serialize(paused));
    REQUIRE(saved);
    REQUIRE_FALSE(saved->learn_from_input);
    const auto invalid = modernime::parseConfigSnapshot(R"({"protocol_version":1,"learn_from_input":"false"})");
    REQUIRE(invalid);
    REQUIRE_FALSE(invalid->learn_from_input);
    REQUIRE_FALSE(modernime::parseConfigSnapshot(R"({"protocol_version":1,"version":-1})"));
    REQUIRE_FALSE(modernime::parseConfigSnapshot(R"({"protocol_version":1,"version":1.5})"));
}

#ifdef MODERN_IME_TEST_ENGLISH
TEST_CASE("panelText_localizesOnlyPresentationAndFollowsTheSelectedLanguage") {
    using namespace modernime;
    PanelText text;
    PanelMode mode{InputMode::Auto, PinyinScheme::ShuangpinXiaohe, false, false, true, false, PunctuationMode::English};
    CHECK(text.modeBadge(mode) == "智能·小鹤·繁·英文标点");
    REQUIRE(text.setEnglish(true));
    CHECK_FALSE(text.setEnglish(true));
    CHECK(text.modeBadge(mode) == "Smart·Xiaohe·Trad·EN punct");
    CHECK(text.annotation(QStringLiteral("开发词")) == QStringLiteral("Tech"));
    CHECK(text.annotation(QStringLiteral("拆字 木+木")) == QStringLiteral("Parts 木+木"));
    CHECK(text.annotation(QStringLiteral("U+4E2D")) == QStringLiteral("U+4E2D"));
    CHECK(text.correctionLabel() == "Typo");
    ConfigSnapshot config;
    CHECK(text.digitHint(true, false, config) == "Type digits");
    CHECK(text.digitHint(false, true, config) == "Add digits · Choose with ←→");
    config.previous_candidate_hotkey = "Control+j";
    config.next_candidate_hotkey = "Control+k";
    CHECK(text.digitHint(true, true, config) == "Type digits · Choose with Ctrl+J / Ctrl+K");
    CHECK(text.voiceStatus(VoiceState::Review) == "Ready to review");
    CHECK(text.voiceErrorText(ErrorCode::AudioStreamSilent) == "No sound from the microphone");
    CHECK(text.voiceErrorHint(ErrorCode::ModelMissing) == "Install or repair the model in Settings → Dictation");
    config.cancel_hotkey = "Alt+Escape";
    config.voice_hotkey = "Control+Shift+k";
    CHECK(text.voiceControlHint(VoiceState::Review, config) == "Enter Insert  Alt+Esc Cancel");
    config.previous_page_hotkey = "Control+Page_Up";
    config.next_page_hotkey = "Control+Page_Down";
    CHECK(text.voiceControlHint(VoiceState::Review, config, 2, 3) == "2/3  Ctrl+PgUp/Ctrl+PgDn Pages  Enter Insert  Alt+Esc Cancel");
    CHECK(text.voiceControlHint(VoiceState::Listening, config) == "Release Ctrl+Shift+K to stop  Alt+Esc Cancel");
    config.voice_trigger = VoiceTriggerMode::Toggle;
    CHECK(text.voiceControlHint(VoiceState::Listening, config) == "Press Ctrl+Shift+K again to stop  Alt+Esc Cancel");
    mode.punctuation = PunctuationMode::Chinese;
    CHECK(text.modeBadge(mode) == "Smart·Xiaohe·Trad·CN punct");
    mode.punctuation = PunctuationMode::Smart;
    CHECK(text.modeBadge(mode) == "Smart·Xiaohe·Trad");
    CHECK(text.modeBadge(mode, true) == "Smart·Xiaohe·Trad·Auto punct");
    mode.punctuation = PunctuationMode::English;
    REQUIRE(text.setEnglish(false));
    CHECK(text.annotation(QStringLiteral("开发词")) == QStringLiteral("开发词"));
    CHECK(text.modeBadge(mode) == "智能·小鹤·繁·英文标点");
}
#endif
