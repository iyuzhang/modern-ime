#include "service/service.h"
#include "service/fcitx_controller.h"

#include "contracts/logging.h"
#include "contracts/voice_model.h"
#include "contracts/xdg.h"
#include "language-core/lexicon_store.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <chrono>

namespace modernime {
namespace {
QString toQString(std::string_view value) { return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size())); }
std::string toString(const QString &value) { return value.toUtf8().toStdString(); }
QString pathString(const std::filesystem::path &path) { return QString::fromStdString(path.string()); }
QJsonArray microphoneSources() {
    QProcess probe;
    probe.start(QStringLiteral("pactl"), {QStringLiteral("-f"), QStringLiteral("json"), QStringLiteral("list"), QStringLiteral("sources")});
    if (!probe.waitForStarted(250) || !probe.waitForFinished(1'000) || probe.exitStatus() != QProcess::NormalExit || probe.exitCode() != 0) return {};
    const auto document = QJsonDocument::fromJson(probe.readAllStandardOutput());
    if (!document.isArray()) return {};
    QJsonArray sources;
    for (const auto value : document.array()) {
        const auto source = value.toObject();
        const auto name = source.value(QStringLiteral("name")).toString();
        if (name.isEmpty() || name.endsWith(QStringLiteral(".monitor"))) continue;
        auto description = source.value(QStringLiteral("description")).toString();
        if (description.isEmpty() || description == QStringLiteral("(null)")) {
            const auto properties = source.value(QStringLiteral("properties")).toObject();
            description = properties.value(QStringLiteral("device.description")).toString();
            if (description.isEmpty()) description = properties.value(QStringLiteral("node.nick")).toString();
        }
        if (description.isEmpty() || description == QStringLiteral("(null)")) description = name;
        sources.append(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("label"), description}, {QStringLiteral("state"), source.value(QStringLiteral("state")).toString()}});
    }
    return sources;
}
bool sourceAppearsAvailable(const QString &source) {
    if (source.isEmpty() || source.endsWith(QStringLiteral(".monitor"))) return false;

    QProcess probe;
    probe.start(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("short"), QStringLiteral("sources")});
    if (!probe.waitForStarted(250) || !probe.waitForFinished(1'000) || probe.exitStatus() != QProcess::NormalExit || probe.exitCode() != 0) {
        // PipeWire's PulseAudio compatibility server can be unavailable while
        // PipeWire itself is still starting. Let the worker provide the final
        // error in that transient case instead of rejecting a valid source.
        return true;
    }

    const auto lines = QString::fromUtf8(probe.readAllStandardOutput()).split(QLatin1Char('\n'));
    for (const auto &line : lines) {
        const auto columns = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (columns.size() >= 2 && columns.at(1) == source) return true;
    }
    return false;
}
}

Service::Service(QObject *parent) : QObject(parent), paths_(xdgPaths()), lexicon_(paths_.data / "user.db") {
    lexicon_.pruneLearned();
    config_healthy_ = loadConfig();
    if (!config_healthy_) logError("service", "could not load or initialize config.json");
    refreshVoiceHotwords();
    initializeVoice();
}

QString Service::lexemeJson(const Lexeme &lexeme) const {
    const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
    const bool promoted = lexeme.kind == "learned" && !lexeme.blocked && !lexeme.pinned &&
                          isLearnedLexemePromoted(lexeme, now);
    const bool probation = lexeme.kind == "learned" && !lexeme.blocked && !lexeme.pinned &&
                           isLearnedLexemeProbation(lexeme, now);
    QJsonObject object;
    object.insert(QStringLiteral("id"), static_cast<qint64>(lexeme.id));
    object.insert(QStringLiteral("reading"), toQString(lexeme.reading));
    object.insert(QStringLiteral("output"), toQString(lexeme.output));
    object.insert(QStringLiteral("language_tag"), toQString(lexeme.language_tag));
    object.insert(QStringLiteral("kind"), toQString(lexeme.kind));
    object.insert(QStringLiteral("pinned"), lexeme.pinned);
    object.insert(QStringLiteral("blocked"), lexeme.blocked);
    object.insert(QStringLiteral("base_weight"), lexeme.base_weight);
    object.insert(QStringLiteral("select_count"), static_cast<qint64>(lexeme.select_count));
    object.insert(QStringLiteral("last_selected_at"), static_cast<qint64>(lexeme.last_selected_at));
    object.insert(QStringLiteral("negative_count"), static_cast<qint64>(lexeme.negative_count));
    object.insert(QStringLiteral("promoted"), promoted);
    object.insert(QStringLiteral("probation"), probation);
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}
QString Service::ListLexemes(const QString &query) {
    auto result = lexicon_.tryList(toString(query));
    if (!result) return {};
    auto &list = *result;
    const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
    const auto tier = [now](const Lexeme &item) {
        if (item.blocked) return 4;
        if (item.pinned) return 0;
        if (item.kind == "manual" || item.kind == "replacement") return 1;
        if (isLearnedLexemePromoted(item, now)) return 2;
        return 3;
    };
    std::stable_sort(list.begin(), list.end(), [&](const Lexeme &left, const Lexeme &right) {
        const int leftTier = tier(left);
        const int rightTier = tier(right);
        if (leftTier != rightTier) return leftTier < rightTier;
        if (leftTier == 2 || leftTier == 3) {
            return learnedLexemeEffectiveScore(left, now) > learnedLexemeEffectiveScore(right, now);
        }
        return false;
    });
    QJsonArray entries;
    for (const auto &lexeme : list) {
        entries.append(QJsonDocument::fromJson(lexemeJson(lexeme).toUtf8()).object());
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("format"), QStringLiteral("modern-ime-lexeme-list")},
                                     {QStringLiteral("version"), 1},
                                     {QStringLiteral("entries"), entries}})
        .toJson(QJsonDocument::Compact);
}
QString Service::UpsertLexeme(const QString &serialized) {
    const auto object = QJsonDocument::fromJson(serialized.toUtf8()).object();
    Lexeme lexeme;
    lexeme.reading = toString(object.value(QStringLiteral("reading")).toString());
    lexeme.output = toString(object.value(QStringLiteral("output")).toString());
    lexeme.language_tag = toString(object.value(QStringLiteral("language_tag")).toString(QStringLiteral("und")));
    lexeme.kind = toString(object.value(QStringLiteral("kind")).toString(QStringLiteral("manual")));
    lexeme.pinned = object.value(QStringLiteral("pinned")).toBool();
    lexeme.blocked = object.value(QStringLiteral("blocked")).toBool();
    lexeme.base_weight = object.value(QStringLiteral("base_weight")).toDouble();
    const auto persisted = lexicon_.upsert(std::move(lexeme));
    if (persisted) {
        ReloadVoiceModels();
        emit LexiconChanged();
    }
    return persisted ? lexemeJson(*persisted) : QString{};
}
bool Service::DeleteLexeme(qlonglong id) {
    return removeLexeme(id, std::nullopt);
}
bool Service::DeleteLexemeIfMatches(qlonglong id, const QString &reading, const QString &output) {
    return removeLexeme(id, LexemeIdentity{toString(reading), toString(output)});
}
bool Service::removeLexeme(qlonglong id, std::optional<LexemeIdentity> expected) {
    const bool result = lexicon_.remove(id, expected);
    if (result) {
        ReloadVoiceModels();
        emit LexiconChanged();
    }
    return result;
}
bool Service::ClearLearned() {
    if (!lexicon_.clearLearned()) return false;
    bool complete = true;
    for (const auto &name : {".model_v2", "user.dict", "user.history", "user.dict.tmp", "user.history.tmp"}) {
        std::error_code ec;
        std::filesystem::remove(paths_.data / "libime" / name, ec);
        if (ec) complete = false;
    }
    if (!ReloadVoiceModels()) complete = false;
    emit LearnedCleared();
    emit LexiconChanged();
    return complete;
}
bool Service::RecordSelection(const QString &reading, const QString &output) {
    if (!config_healthy_ || !config_.learn_from_input) return false;
    const auto readingValue = toString(reading);
    const auto outputValue = toString(output);
    const bool result = lexicon_.recordSelection(readingValue, outputValue);
    if (!result) return false;
    emit LexiconChanged();
    const auto entries = lexicon_.matching(readingValue);
    if (std::any_of(entries.cbegin(), entries.cend(), [&outputValue](const Lexeme &entry) {
            return entry.output == outputValue && voiceHotwordForLexeme(entry).has_value();
        })) {
        voice_hotword_refresh_timer_.start();
    }
    return true;
}
bool Service::RecordInputPreference(const QString &token, const QString &scope, bool literal) {
    if (!config_healthy_ || !config_.learn_from_input) return false;
    const auto normalizedToken = token.trimmed().toLower();
    const auto normalizedScope = scope.trimmed().toLower();
    const bool result = lexicon_.recordInputPreference(toString(normalizedToken), toString(normalizedScope), literal);
    if (!result) return false;
    emit LexiconChanged();
    return true;
}
bool Service::RecordCommit(const QString &reading, const QString &output, const QString &scope, bool literal) {
    return RecordCommitV2(reading, output, scope, literal, true, 0.0);
}
bool Service::RecordCommitV2(const QString &reading, const QString &output, const QString &scope,
                             bool literal, bool recordLexeme, double baseWeight) {
    if (!config_healthy_ || !config_.learn_from_input) return false;
    const auto readingValue = toString(reading.trimmed().toLower());
    const auto outputValue = toString(output);
    const auto scopeValue = toString(scope.trimmed().toLower());
    const bool result = lexicon_.recordCommit(readingValue, outputValue, scopeValue, literal, recordLexeme, baseWeight);
    if (!result) return false;
    // Only the committing engine already applied this change. Deliver the
    // acknowledgement and the public invalidation in order on one connection.
    if (calledFromDBus()) {
        connection().send(QDBusMessage::createTargetedSignal(
            message().service(), QStringLiteral("/org/modernime/Service1"),
            QStringLiteral("org.modernime.Service1"), QStringLiteral("CommitApplied")));
    }
    emit LexiconChanged();
    if (!literal && recordLexeme) {
        const auto entries = lexicon_.matching(readingValue);
        if (std::any_of(entries.cbegin(), entries.cend(), [&outputValue](const Lexeme &entry) {
                return entry.output == outputValue && voiceHotwordForLexeme(entry).has_value();
            })) {
            voice_hotword_refresh_timer_.start();
        }
    }
    return true;
}
bool Service::PenalizeLexeme(const QString &reading, const QString &output) {
    if (!config_healthy_ || !config_.learn_from_input) return false;
    const auto readingValue = toString(reading.trimmed().toLower());
    const auto outputValue = toString(output);
    const bool result = lexicon_.penalizeEntry(readingValue, outputValue);
    if (!result) return false;
    emit LexiconChanged();
    return true;
}
bool Service::ForgetCandidate(const QString &reading, const QString &output) {
    const bool result = lexicon_.blockEntry(toString(reading), toString(output));
    if (!result) return false;
    ReloadVoiceModels();
    emit LexiconChanged();
    return true;
}
QString Service::ListDictionaries() {
    QJsonArray dicts;
    const auto appendFile = [&](const QString &path, const QString &source) {
        QFileInfo info(path);
        if (!info.exists() || !info.isFile()) return;
        dicts.append(QJsonObject{{QStringLiteral("name"), info.fileName()},
                                 {QStringLiteral("path"), info.absoluteFilePath()},
                                 {QStringLiteral("source"), source},
                                 {QStringLiteral("size_kb"), static_cast<qint64>((info.size() + 1023) / 1024)}});
    };
    appendFile(QStringLiteral("/usr/share/libime/sc.dict"), QStringLiteral("system"));
    appendFile(QStringLiteral("/usr/share/libime/extb.dict"), QStringLiteral("system"));
    const auto scanDir = [&](const QString &dirPath, const QString &source) {
        QDir dir(dirPath);
        if (!dir.exists()) return;
        for (const auto &entry : dir.entryInfoList({QStringLiteral("*.dict"), QStringLiteral("*.txt")}, QDir::Files, QDir::Name)) {
            appendFile(entry.absoluteFilePath(), source);
        }
    };
    const auto userDictDir = pathString(paths_.data / "dicts");
    scanDir(userDictDir, QStringLiteral("user"));
    scanDir(QStringLiteral("/usr/share/fcitx5/pinyin/dictionaries"), QStringLiteral("fcitx5"));
    QJsonObject result;
    result.insert(QStringLiteral("user_dict_dir"), userDictDir);
    result.insert(QStringLiteral("dictionaries"), dicts);
    return QJsonDocument(result).toJson(QJsonDocument::Compact);
}
bool Service::ReloadDictionaries() {
    emit DictionariesChanged();
    return true;
}
bool Service::DeleteDictionary(const QString &name) {
    if (name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) ||
        name == QStringLiteral(".") || name == QStringLiteral("..") ||
        (!name.endsWith(QStringLiteral(".dict")) && !name.endsWith(QStringLiteral(".txt")))) {
        return false;
    }
    const auto target = pathString(paths_.data / "dicts" / toString(name));
    if (!QFile::exists(target) || !QFile::remove(target)) return false;
    emit DictionariesChanged();
    return true;
}
QString Service::ExportLexicon() { return toQString(lexicon_.exportJson()); }
bool Service::ImportLexicon(const QString &serialized) {
    std::string reason;
    const bool result = lexicon_.importJson(toString(serialized), &reason);
    if (result) {
        ReloadVoiceModels();
        emit LexiconChanged();
    } else {
        logError("service", reason);
    }
    return result;
}
QString Service::Diagnostics() {
    const auto config = paths_.config; const auto data = paths_.data; const auto state = paths_.state;
    const auto fcitx = fcitxStatus();
    const auto selectedModelDirectory = pathString(paths_.data / "models" / config_.model_id);
    const auto selectedModel = loadVoiceModelSpec(selectedModelDirectory);
    const bool selectedModelAvailable = selectedModel && selectedModel->id == toQString(config_.model_id);
    const auto workerStatus = voiceWorkerStatus();
    QJsonObject result;
    result.insert(QStringLiteral("protocol_version"), static_cast<int>(kProtocolVersion));
    result.insert(QStringLiteral("service_pid"), QCoreApplication::applicationPid());
    result.insert(QStringLiteral("config_healthy"), config_healthy_ && configFileMatches());
    result.insert(QStringLiteral("shortcuts_reset"), shortcuts_reset_);
    result.insert(QStringLiteral("config_path"), pathString(config));
    result.insert(QStringLiteral("data_path"), pathString(data));
    result.insert(QStringLiteral("state_path"), pathString(state));
    result.insert(QStringLiteral("lexicon_healthy"), lexicon_.healthy());
    result.insert(QStringLiteral("lexicon_error"), toQString(lexicon_.lastError()));
    result.insert(QStringLiteral("voice_worker_running"), voice_worker_.state() != QProcess::NotRunning);
    result.insert(QStringLiteral("voice_worker"), workerStatus);
    result.insert(QStringLiteral("selected_microphone"), toQString(config_.microphone));
    result.insert(QStringLiteral("selected_microphone_available"), selectedMicrophoneAvailable());
    result.insert(QStringLiteral("model_id"), toQString(config_.model_id));
    result.insert(QStringLiteral("selected_model_available"), selectedModelAvailable);
    result.insert(QStringLiteral("version"), QStringLiteral(MODERN_IME_VERSION));
    result.insert(QStringLiteral("fcitx_running"), fcitx.running);
    result.insert(QStringLiteral("fcitx_registers_modernime"), fcitx.registered);
    result.insert(QStringLiteral("fcitx_group_available"), fcitx.group_available);
    result.insert(QStringLiteral("profile_contains_modernime"), fcitx.in_group);
    result.insert(QStringLiteral("fcitx_active"), fcitx.active);
    return QJsonDocument(result).toJson(QJsonDocument::Compact);
}
QString Service::ListMicrophones() { return QJsonDocument(microphoneSources()).toJson(QJsonDocument::Compact); }
QString Service::ListVoiceModels() {
    QJsonArray models;
    QDir root(pathString(paths_.data / "models"));
    for (const auto &directory : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QString error;
        const auto spec = loadVoiceModelSpec(directory.absoluteFilePath(), &error);
        if (!spec || spec->id != directory.fileName()) continue;
        QString label = spec->id;
        QString description = QStringLiteral("本地语音模型");
        if (spec->id == QString::fromLatin1(kDefaultVoiceModel)) {
            label = QStringLiteral("普通话优先（推荐）");
            description = QStringLiteral("2025 中文离线模型；短词、专名与普通话识别准确率优先");
        } else if (spec->id == QString::fromLatin1(kLegacyBilingualVoiceModel)) {
            label = QStringLiteral("中英混输（兼容）");
            description = QStringLiteral("2023 中英离线模型；英文识别更好，中文准确率略低于推荐模型");
        }
        models.append(QJsonObject{{QStringLiteral("id"), spec->id},
                                  {QStringLiteral("label"), label},
                                  {QStringLiteral("description"), description},
                                  {QStringLiteral("license"), spec->license},
                                  {QStringLiteral("source"), spec->source},
                                  {QStringLiteral("supports_hotwords"), spec->supports_hotwords},
                                  {QStringLiteral("selected"), spec->id == toQString(config_.model_id)}});
    }
    return QJsonDocument(models).toJson(QJsonDocument::Compact);
}
bool Service::RepairFcitx() { return enableInCurrentGroup(); }
bool Service::ReloadVoiceModels() {
    const bool ok = refreshVoiceHotwords();
    restartVoiceWorkerForModelConfig();
    return ok;
}

bool Service::refreshVoiceHotwords() {
    const auto path = pathString(paths_.data / "voice-hotwords.txt");
    const auto selectedModel = loadVoiceModelSpec(pathString(paths_.data / "models" / config_.model_id));
    if (config_.microphone.empty() || !selectedModel || !selectedModel->supports_hotwords) {
        return !QFile::exists(path) || QFile::remove(path);
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) {
        logError("voice", "unable to update voice hotwords");
        return false;
    }
    constexpr qsizetype kMaximumHotwords = 256;
    const auto lexemes = lexicon_.tryList();
    if (!lexemes) return false;
    QSet<QString> supportedTokens;
    const bool validateCharacters = selectedModel->modeling_unit == QStringLiteral("cjkchar");
    if (validateCharacters) {
        QFile tokens(selectedModel->tokens);
        if (tokens.open(QIODevice::ReadOnly)) {
            while (!tokens.atEnd()) {
                const auto line = QString::fromUtf8(tokens.readLine()).trimmed();
                const auto separator = line.lastIndexOf(QLatin1Char(' '));
                if (separator > 0) supportedTokens.insert(line.first(separator));
            }
        }
    }
    QSet<QString> written;
    const auto append = [&](const Lexeme &lexeme) {
        if (written.size() >= kMaximumHotwords) return;
        const auto hotword = voiceHotwordForLexeme(lexeme);
        if (!hotword || written.contains(hotword->phrase)) return;
        if (validateCharacters) {
            const auto characters = hotword->phrase.toUcs4();
            if (std::any_of(characters.cbegin(), characters.cend(), [&supportedTokens](char32_t character) {
                    if (QChar::isSpace(character)) return false;
                    return !supportedTokens.contains(QString::fromUcs4(&character, 1));
                })) return;
        }
        file.write(hotword->phrase.toUtf8());
        if (hotword->score > 0.0F) file.write(QStringLiteral(" :%1").arg(hotword->score, 0, 'f', 1).toUtf8());
        file.write("\n");
        written.insert(hotword->phrase);
    };
    // Curated words must never be displaced by a large learned history.
    for (const auto &lexeme : *lexemes) {
        if (lexeme.pinned || lexeme.kind == "manual" || lexeme.kind == "replacement") append(lexeme);
    }
    for (const auto &lexeme : *lexemes) {
        if (!lexeme.pinned && lexeme.kind == "learned") append(lexeme);
    }
    if (file.commit()) return true;
    logError("voice", "unable to commit voice hotwords");
    return false;
}

bool Service::selectedMicrophoneAvailable() const {
    return sourceAppearsAvailable(toQString(config_.microphone));
}

void Service::Shutdown() { QCoreApplication::quit(); }

} // namespace modernime
