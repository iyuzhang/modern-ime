#include "settings/settings_controller.h"

#include "contracts/contracts.h"
#include "contracts/fcitx_bus.h"
#include "contracts/hotkeys.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

#include <utility>

namespace modernime {
namespace {

const auto serviceName = QStringLiteral("org.modernime.Service1");
const auto servicePath = QStringLiteral("/org/modernime/Service1");

QVariantMap parseSnapshot(const QVariant &reply) {
    const auto object = QJsonDocument::fromJson(reply.toString().toUtf8()).object();
    if (object.value(QStringLiteral("protocol_version")).toInt() != static_cast<int>(kProtocolVersion)) return {};
    return object.toVariantMap();
}

} // namespace

SettingsController::SettingsController(const QString &installerDirectory, QObject *parent)
    : QObject(parent), installer_directory_(installerDirectory) {
    configureInstaller(voice_installer_, true);
    configureInstaller(dict_installer_, false);
    watchServices();
    refresh();
}

SettingsController::~SettingsController() {
    for (auto *process : {&voice_installer_.process, &dict_installer_.process}) {
        process->disconnect(this);
        if (process->state() == QProcess::NotRunning) continue;
        process->terminate();
        if (!process->waitForFinished(3'000)) {
            process->kill();
            process->waitForFinished(1'000);
        }
    }
}

QVariantMap SettingsController::config() const { return config_; }

QVariantMap SettingsController::previewConfig() const {
    auto preview = config_;
    preview.insert(preview_);
    return preview;
}

bool SettingsController::adjusting() const { return !preview_.isEmpty(); }
QVariantMap SettingsController::diagnostics() const { return diagnostics_; }
bool SettingsController::connected() const { return !config_.isEmpty() && !diagnostics_.isEmpty(); }
bool SettingsController::wayland() const {
    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland")) ||
           qgetenv("XDG_SESSION_TYPE") == "wayland";
}

void SettingsController::retranslate() {
    emit voiceChanged();
    emit voiceModelInstallChanged();
    emit dictInstallChanged();
}

bool SettingsController::refreshing() const { return refreshing_; }
bool SettingsController::saving() const { return saving_ || adjusting(); }
QVariantList SettingsController::microphones() const { return microphones_; }

void SettingsController::refresh() {
    const auto id = ++refresh_request_;
    refreshing_ = true;
    emit statusChanged();
    request(QStringLiteral("GetConfig"), {}, [this, id](const QVariant &reply) {
        if (id != refresh_request_) return;
        const auto snapshot = parseSnapshot(reply);
        if (!snapshot.contains(QStringLiteral("input_mode"))) return disconnectService();
        if (snapshot != config_) {
            config_ = snapshot;
            emit configChanged();
        }
        refreshDiagnostics(id, 2);
    });
}

void SettingsController::refreshVoice() {
    if (!connected()) return;
    request(QStringLiteral("ListMicrophones"), {}, [this](const QVariant &reply) {
        microphones_ = QJsonDocument::fromJson(reply.toString().toUtf8()).array().toVariantList();
        emit voiceChanged();
    });
    request(QStringLiteral("ListVoiceModels"), {}, [this](const QVariant &reply) {
        voice_models_ = QJsonDocument::fromJson(reply.toString().toUtf8()).array().toVariantList();
        emit voiceChanged();
    });
}

QString SettingsController::hotkeyConflict(const QString &field, const QString &key, const QVariantMap &actionNames) const {
    if (key.isEmpty()) return {};
    const auto binding = key.toStdString();
    switch (editingShortcut(binding)) {
    case EditingShortcut::Forget: return tr("遗忘候选词");
    case EditingShortcut::MoveSyllable: return tr("按音节移动光标");
    case EditingShortcut::DeleteSyllable: return tr("删除前一个音节");
    case EditingShortcut::MoveBoundary: return tr("光标跳至首尾");
    case EditingShortcut::DeleteForward: return tr("向前删除字符");
    case EditingShortcut::None: break;
    }
    const auto identity = hotkeyIdentity(binding);
    for (auto item = actionNames.cbegin(); item != actionNames.cend(); ++item) {
        if (item.key() == field) continue;
        const auto current = config_.value(item.key()).toString();
        if (!current.isEmpty() && hotkeyIdentity(current.toStdString()) == identity) return item.value().toString();
    }
    return {};
}

QString SettingsController::formatHotkey(const QString &key) const {
    return key.isEmpty() ? tr("未设置") : QString::fromStdString(hotkeyLabel(key.toStdString(), " + "));
}

void SettingsController::adjustConfig(const QVariantMap &updates) {
    if (!connected() || updates.isEmpty() || (saving_ && !adjusting())) return;
    // Preview input and appearance edits immediately. Keep one request in flight and one patch behind it.
    const bool queued = adjusting();
    preview_.insert(updates);
    if (queued) queued_.insert(updates);
    else saveConfig(updates);
    emit configChanged();
}

void SettingsController::saveConfig(const QVariantMap &updates) {
    auto next = config_;
    next.insert(updates);
    const auto version = next.value(QStringLiteral("version")).toULongLong();
    const bool nativeTheme = (updates.contains(QStringLiteral("theme")) || preview_.contains(QStringLiteral("theme"))) &&
                             (wayland() || next.value(QStringLiteral("candidate_ui_mode")) == QStringLiteral("native"));
    const auto payload = QJsonDocument::fromVariant(next).toJson(QJsonDocument::Compact);
    submit(QStringLiteral("UpdateConfig"), {QString::fromUtf8(payload)}, [this, nativeTheme, version](const QVariant &reply) {
        finishConfigSave(reply, version, nativeTheme);
    });
}

void SettingsController::copyDiagnostics() {
    if (!connected()) return;
    QJsonObject report{{QStringLiteral("settings_version"), QGuiApplication::applicationVersion()},
                       {QStringLiteral("qt_version"), QString::fromLatin1(qVersion())},
                       {QStringLiteral("platform"), QGuiApplication::platformName()},
                       {QStringLiteral("protocol_version"), static_cast<int>(kProtocolVersion)}};
    // Include only known booleans so future fields cannot expose user or device data.
    for (const auto *name : {"fcitx_running", "fcitx_registers_modernime", "fcitx_group_available",
                             "profile_contains_modernime", "fcitx_active", "config_healthy",
                             "shortcuts_reset", "lexicon_healthy",
                             "voice_worker_running", "selected_microphone_available", "selected_model_available", "voice_runtime_available"}) {
        const auto key = QString::fromLatin1(name);
        const auto value = diagnostics_.value(key);
        if (value.typeId() == QMetaType::Bool) report.insert(key, value.toBool());
    }
    QGuiApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(report).toJson()));
    emit notification(tr("已复制诊断摘要，不含路径、设备名或输入内容。"));
}

void SettingsController::finishConfigSave(const QVariant &reply, quint64 version, bool nativeTheme) {
    bool ok = reply.toBool();
    if (adjusting()) {
        if (ok && !queued_.isEmpty()) {
            // Only extend the version just confirmed by ConfigChanged. Another writer may have intervened.
            if (config_.value(QStringLiteral("version")).toULongLong() == version + 1) {
                saveConfig(std::exchange(queued_, {}));
                return;
            }
            ok = false;
        }
        preview_.clear();
        queued_.clear();
        emit savingChanged();
        emit configChanged();
    } else if (!ok) {
        emit configChanged();
    }
    if (reply.isValid() && (!ok || !diagnostics_.value(QStringLiteral("config_healthy"), true).toBool())) refresh();
    emit configSaved(ok);
    if (!reply.isValid()) return;
    if (!ok) {
        emit notification(tr("部分设置未能保存，正在刷新。请检查快捷键冲突和文件写入权限。"), true);
        return;
    }
    emit notification(nativeTheme ? tr("已保存 X11 主题。当前原生面板的配色未更改。") : tr("设置已保存"));
}

void SettingsController::watchServices() {
    auto bus = QDBusConnection::sessionBus();
    auto *watcher = new QDBusServiceWatcher(serviceName, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    watcher->addWatchedService(fcitxbus::kService);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &name, const QString &oldOwner, const QString &newOwner) {
                if (name == fcitxbus::kService) return onFcitxChanged();
                if (!oldOwner.isEmpty()) disconnectService();
                if (!newOwner.isEmpty() && !refreshing_) refresh();
            });
    bus.connect(serviceName, servicePath, serviceName, QStringLiteral("ConfigChanged"),
                this, SLOT(syncConfig(qulonglong,QString)));
    bus.connect(serviceName, servicePath, serviceName, QStringLiteral("LexiconChanged"),
                this, SLOT(onLexiconChanged()));
    bus.connect(serviceName, servicePath, serviceName, QStringLiteral("DictionariesChanged"),
                this, SLOT(refreshDictionaries()));
    bus.connect(fcitxbus::kService, fcitxbus::kPath, fcitxbus::kInterface, QStringLiteral("InputMethodGroupsChanged"),
                this, SLOT(onFcitxChanged()));
}

void SettingsController::disconnectService() {
    ++connection_epoch_;
    ++input_method_request_;
    checking_input_method_ = false;
    refreshing_ = false;
    config_.clear();
    preview_.clear();
    queued_.clear();
    diagnostics_.clear();
    lexemes_.clear();
    microphones_.clear();
    voice_models_.clear();
    dictionaries_.clear();
    user_dict_dir_.clear();
    if (saving_) {
        saving_ = false;
        emit savingChanged();
        emit notification(tr("服务已断开，请重新连接后核对修改是否生效。"), true);
    }
    emit statusChanged();
    emit configChanged();
    emit lexemesChanged();
    emit voiceChanged();
    emit dictionariesChanged();
}

void SettingsController::refreshDiagnostics(quint64 requestId, int retries) {
    if (requestId != refresh_request_ || !refreshing_) return;
    request(QStringLiteral("Diagnostics"), {}, [this, requestId, retries](const QVariant &reply) {
        if (requestId != refresh_request_) return;
        const auto snapshot = parseSnapshot(reply);
        if (!snapshot.contains(QStringLiteral("fcitx_registers_modernime"))) return disconnectService();
        // Allow Fcitx to finish loading its add-ons after it acquires the bus name.
        if (retries > 0 && snapshot.value(QStringLiteral("fcitx_running")).toBool() &&
            !snapshot.value(QStringLiteral("fcitx_group_available"), true).toBool()) {
            QTimer::singleShot(500, this, [this, requestId, retries] { refreshDiagnostics(requestId, retries - 1); });
            return;
        }
        diagnostics_ = snapshot;
        refreshing_ = false;
        emit statusChanged();
    });
}

void SettingsController::syncConfig(qulonglong, const QString &serialized) {
    if (!connected()) return;
    const auto snapshot = parseSnapshot(serialized);
    if (!snapshot.contains(QStringLiteral("input_mode"))) return;
    const bool voiceSelectionChanged = snapshot.value(QStringLiteral("microphone")) != config_.value(QStringLiteral("microphone")) ||
                              snapshot.value(QStringLiteral("model_id")) != config_.value(QStringLiteral("model_id"));
    config_ = snapshot;
    emit configChanged();
    if (voiceSelectionChanged) refresh();
}

void SettingsController::onFcitxChanged() {
    if (connected()) QTimer::singleShot(100, this, [this] { if (connected()) refresh(); });
}

void SettingsController::request(const QString &method, const QVariantList &args, Completion done, int timeout) {
    auto message = QDBusMessage::createMethodCall(serviceName, servicePath, serviceName, method);
    message.setArguments(args);
    const auto epoch = connection_epoch_;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, timeout), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, epoch, done = std::move(done)] {
        watcher->deleteLater();
        if (epoch != connection_epoch_) return;
        const auto reply = watcher->reply();
        done(reply.type() == QDBusMessage::ReplyMessage ? reply.arguments().value(0) : QVariant{});
    });
}

void SettingsController::submit(const QString &method, const QVariantList &args, Completion done) {
    if (!connected() || saving_) return;
    saving_ = true;
    emit savingChanged();
    request(method, args, [this, done = std::move(done)](const QVariant &reply) {
        saving_ = false;
        if (!adjusting()) emit savingChanged();
        if (!reply.isValid()) {
            emit notification(tr("服务没有响应，请刷新后核对修改是否生效。"), true);
            refresh();
        }
        done(reply);
    }, 15'000);
}

} // namespace modernime
