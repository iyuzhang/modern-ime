#include "service/service.h"

#include "contracts/hotkeys.h"
#include "contracts/voice_model.h"
#include "service/fcitx_controller.h"

#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

#include <limits>

namespace modernime {
namespace {

constexpr qsizetype kConfigLimit = kMaxConfigBytes;

bool validMicrophone(const std::string &name);
void preserveExtensions(QJsonObject &next, const QJsonObject &original);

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
    if (!parsed || restoreInvalidHotkeys(*parsed) || !validMicrophone(parsed->microphone) ||
        !isValidVoiceModelId(QString::fromStdString(parsed->model_id))) return false;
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
    const auto path = paths_.config / "config.json";
    const auto state = userFileState(path);
    if (state == UserFileState::Missing) return saveConfig(config_);
    if (state != UserFileState::Regular) return false;
    QFile file(QString::fromStdString(path.string()));
    if (!file.open(QIODevice::ReadOnly) || file.size() > kConfigLimit) return false;
    config_source_ = file.readAll();
    const auto parsed = parseConfigSnapshot(config_source_.toStdString());
    if (!parsed || parsed->version >= std::numeric_limits<qint64>::max()) return false;
    config_ = *parsed;
    shortcuts_reset_ = restoreInvalidHotkeys(config_);
    if (!validMicrophone(config_.microphone)) config_.microphone.clear();
    if (!isValidVoiceModelId(QString::fromStdString(config_.model_id))) config_.model_id = kDefaultVoiceModel;
    return true;
}

bool Service::configFileMatches() const {
    const auto path = paths_.config / "config.json";
    const auto state = userFileState(path);
    if (state == UserFileState::Missing) return config_source_.isNull();
    if (state != UserFileState::Regular) return false;
    QFile source(QString::fromStdString(path.string()));
    return source.open(QIODevice::ReadOnly) && source.size() == config_source_.size() && source.readAll() == config_source_;
}

bool Service::saveConfig(ConfigSnapshot updated) {
    if (config_.version >= std::numeric_limits<qint64>::max() || !configFileMatches()) return false;
    updated.version = config_.version + 1;
    auto document = asObject(updated);
    preserveExtensions(document, QJsonDocument::fromJson(config_source_).object());
    const auto bytes = QJsonDocument(document).toJson(QJsonDocument::Compact);
    if (bytes.size() > kConfigLimit) return false;
    QSaveFile file(QString::fromStdString((paths_.config / "config.json").string()));
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(bytes) != bytes.size() || !file.commit()) return false;
    config_source_ = bytes;
    shortcuts_reset_ = false;
    config_ = std::move(updated);
    return true;
}

namespace {

bool validMicrophone(const std::string &name) {
    return !name.ends_with(".monitor") && name.size() <= 1024 && name.find('\0') == std::string::npos;
}

void preserveExtensions(QJsonObject &next, const QJsonObject &original) {
    for (auto it = original.begin(); it != original.end(); ++it) {
        if (it.key() == QStringLiteral("shift_mode_toggle")) continue;
        const auto known = next.value(it.key());
        if (known.isUndefined()) {
            next.insert(it.key(), it.value());
        } else if (known.isObject() && it.value().isObject()) {
            auto nested = known.toObject();
            preserveExtensions(nested, it.value().toObject());
            next.insert(it.key(), nested);
        }
    }
}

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
