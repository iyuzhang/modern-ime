#include "service/service.h"

#include "contracts/voice_model.h"
#include "service/fcitx_controller.h"

#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

#include <fcitx-utils/key.h>

#include <array>
#include <limits>
#include <set>

namespace modernime {
namespace {

constexpr qsizetype kConfigLimit = 64 * 1024;

QJsonObject asObject(const ConfigSnapshot &snapshot);
bool applyChanges(QJsonObject &target, const QJsonObject &changes);

} // namespace

QString Service::GetConfig() { return QString::fromStdString(serialize(config_)); }

bool Service::UpdateConfig(const QString &serialized) {
    if (!config_healthy_ || serialized.size() > kConfigLimit) return false;
    auto changes = QJsonDocument::fromJson(serialized.toUtf8()).object();
    if (changes.value(QStringLiteral("protocol_version")).toInt() != static_cast<int>(kProtocolVersion)) return false;
    if (changes.contains(QStringLiteral("version")) &&
        changes.value(QStringLiteral("version")).toInteger(-1) != static_cast<qint64>(config_.version)) return false;

    // Legacy clients sent single-field updates without an input_mode or control_mode_toggle.
    if (!changes.contains(QStringLiteral("input_mode")) && changes.value(QStringLiteral("chinese_mode")).isBool()) {
        changes.insert(QStringLiteral("input_mode"), changes.value(QStringLiteral("chinese_mode")).toBool()
                           ? QStringLiteral("auto") : QStringLiteral("english"));
    }
    if (changes.contains(QStringLiteral("shift_mode_toggle"))) {
        if (!changes.contains(QStringLiteral("control_mode_toggle")))
            changes.insert(QStringLiteral("control_mode_toggle"), changes.value(QStringLiteral("shift_mode_toggle")));
        changes.remove(QStringLiteral("shift_mode_toggle"));
    }
    auto next = asObject(config_);
    if (!applyChanges(next, changes)) return false;
    auto parsed = parseConfigSnapshot(QJsonDocument(next).toJson(QJsonDocument::Compact).toStdString());
    if (!parsed || !validHotkeys(*parsed)) return false;
    next.insert(QStringLiteral("chinese_mode"), parsed->chinese_mode);
    if (asObject(*parsed) != next) return false;
    const bool deviceChanged = parsed->microphone != config_.microphone || parsed->model_id != config_.model_id;
    if (!saveConfig(std::move(*parsed))) return false;
    reloadEngine();
    emit ConfigChanged(config_.version, GetConfig());
    if (deviceChanged) {
        if (voice_.active()) failSession(ErrorCode::FocusChanged);
        ReloadVoiceModels();
    }
    return true;
}

bool Service::loadConfig() {
    QFile file(QString::fromStdString((paths_.config / "config.json").string()));
    if (!file.exists()) return saveConfig(config_);
    if (!file.open(QIODevice::ReadOnly) || file.size() > kConfigLimit) return false;
    config_source_ = file.readAll();
    const auto parsed = parseConfigSnapshot(config_source_.toStdString());
    if (!parsed || parsed->version >= std::numeric_limits<qint64>::max()) return false;
    config_ = *parsed;
    if (!isValidVoiceModelId(QString::fromStdString(config_.model_id))) config_.model_id = kDefaultVoiceModel;
    return true;
}

bool Service::configFileMatches() const {
    QFile source(QString::fromStdString((paths_.config / "config.json").string()));
    if (!source.exists()) return config_source_.isNull();
    return source.open(QIODevice::ReadOnly) && source.size() == config_source_.size() && source.readAll() == config_source_;
}

bool Service::saveConfig(ConfigSnapshot updated) {
    if (config_.version >= std::numeric_limits<qint64>::max() || !configFileMatches()) return false;
    updated.version = config_.version + 1;
    const auto bytes = QByteArray::fromStdString(serialize(updated));
    QSaveFile file(QString::fromStdString((paths_.config / "config.json").string()));
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(bytes) != bytes.size() || !file.commit()) return false;
    config_source_ = bytes;
    config_ = std::move(updated);
    return true;
}

bool Service::validHotkeys(const ConfigSnapshot &config) const {
    if (!isValidVoiceModelId(QString::fromStdString(config.model_id)) || config.microphone.ends_with(".monitor") ||
        config.microphone.size() > 1024 || config.microphone.find('\0') != std::string::npos) return false;
    const fcitx::Key modeKey(config.mode_toggle_hotkey);
    if (!modeKey.isValid() || modeKey.isModifier() ||
        !(modeKey.states().test(fcitx::KeyState::Ctrl) || modeKey.states().test(fcitx::KeyState::Alt) ||
          modeKey.states().test(fcitx::KeyState::Shift) || modeKey.states().test(fcitx::KeyState::Super))) return false;
    for (const auto *binding : {&config.mode_toggle_hotkey, &config.punctuation_toggle_hotkey,
                                &config.traditional_toggle_hotkey, &config.voice_hotkey}) {
        const fcitx::Key key(*binding);
        const auto states = key.states();
        if (!states.test(fcitx::KeyState::Ctrl) && !states.test(fcitx::KeyState::Alt) &&
            !states.test(fcitx::KeyState::Super) && QChar::isPrint(fcitx::Key::keySymToUnicode(key.sym()))) return false;
    }
    const std::array<std::string, 10> bindings{
        config.mode_toggle_hotkey,
        config.punctuation_toggle_hotkey,
        config.traditional_toggle_hotkey,
        config.voice_hotkey,
        config.cancel_hotkey,
        config.commit_raw_hotkey,
        config.previous_page_hotkey,
        config.next_page_hotkey,
        config.previous_candidate_hotkey,
        config.next_candidate_hotkey,
    };
    std::set<std::string> seen;
    for (const auto &binding : bindings) {
        const fcitx::Key key(binding);
        if (!key.isValid() || key.isModifier() || !seen.insert(key.normalize().toString()).second) return false;
    }
    return true;
}

namespace {

QJsonObject asObject(const ConfigSnapshot &snapshot) {
    return QJsonDocument::fromJson(QByteArray::fromStdString(serialize(snapshot))).object();
}

bool applyChanges(QJsonObject &target, const QJsonObject &changes) {
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        const auto original = target.value(it.key());
        if (original.type() != it.value().type()) return false;
        if (original.isObject()) {
            auto nested = original.toObject();
            if (!applyChanges(nested, it.value().toObject())) return false;
            target.insert(it.key(), nested);
        } else {
            target.insert(it.key(), it.value());
        }
    }
    return true;
}

} // namespace
} // namespace modernime
