#include "settings/settings_controller.h"

#include "contracts/contracts.h"
#include "contracts/voice_model.h"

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

namespace modernime {
namespace {

const auto serviceName = QStringLiteral("org.modernime.Service1");
const auto servicePath = QStringLiteral("/org/modernime/Service1");
const auto fcitxName = QStringLiteral("org.fcitx.Fcitx5");
const auto fcitxController = QStringLiteral("org.fcitx.Fcitx.Controller1");

QVariantMap parseSnapshot(const QVariant &reply) {
    const auto object = QJsonDocument::fromJson(reply.toString().toUtf8()).object();
    if (object.value(QStringLiteral("protocol_version")).toInt() != static_cast<int>(kProtocolVersion)) return {};
    return object.toVariantMap();
}

QDBusMessage fcitxCall(const QString &method) {
    auto message = QDBusMessage::createMethodCall(fcitxName, QStringLiteral("/controller"), fcitxController, method);
    message.setAutoStartService(false);
    return message;
}

} // namespace

SettingsController::SettingsController(QObject *parent) : QObject(parent) {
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
bool SettingsController::saving() const { return saving_; }
QVariantList SettingsController::microphones() const { return microphones_; }
QVariantList SettingsController::voiceModels() const {
    QVariantList models;
    for (const auto &entry : voice_models_) {
        auto item = entry.toMap();
        const auto id = item.value(QStringLiteral("id")).toString();
        if (id == QString::fromLatin1(kDefaultVoiceModel)) {
            item.insert(QStringLiteral("label"), tr("普通话优先（推荐）"));
            item.insert(QStringLiteral("description"), tr("2025 中文离线模型，适合普通话、短词与专名。"));
        } else if (id == QString::fromLatin1(kLegacyBilingualVoiceModel)) {
            item.insert(QStringLiteral("label"), tr("中英混输（兼容）"));
            item.insert(QStringLiteral("description"), tr("2023 中英离线模型，适合夹杂英文的听写。"));
        } else {
            item.insert(QStringLiteral("description"), tr("本地语音模型"));
        }
        models.append(item);
    }
    return models;
}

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

void SettingsController::saveConfig(const QVariantMap &updates) {
    auto next = config_;
    next.insert(updates);
    const auto payload = QJsonDocument::fromVariant(next).toJson(QJsonDocument::Compact);
    submit(QStringLiteral("UpdateConfig"), {QString::fromUtf8(payload)}, [this](const QVariant &reply) {
        const bool ok = reply.toBool();
        if (!ok) emit configChanged();
        if (reply.isValid() && (!ok || !diagnostics_.value(QStringLiteral("config_healthy"), true).toBool())) refresh();
        emit configSaved(ok);
        if (!reply.isValid()) return;
        emit notification(ok ? tr("设置已保存")
                             : tr("未保存，已请求刷新。请核对最新设置、快捷键冲突和写入权限。"), !ok);
    });
}

void SettingsController::repairFcitx() {
    submit(QStringLiteral("RepairFcitx"), {}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        const bool ok = reply.toBool();
        emit notification(ok ? tr("已加入当前输入法组。现在可以切换并试打。")
                             : tr("启用失败。请在「诊断」检查 Fcitx5 和当前输入法组。"), !ok);
        refresh();
    });
}

void SettingsController::switchForTyping() { queryInputMethod(true); }

void SettingsController::checkInputMethod() {
    if (!checking_input_method_ && !refreshing_) queryInputMethod(false);
}

void SettingsController::queryInputMethod(bool switchToModernIme) {
    const auto *window = QGuiApplication::focusWindow();
    if (!connected() || !window || !diagnostics_.value(QStringLiteral("profile_contains_modernime")).toBool()) return;

    auto bus = QDBusConnection::sessionBus();
    if (switchToModernIme) {
        auto message = fcitxCall(QStringLiteral("SetCurrentIM"));
        message << QStringLiteral("modernime");
        bus.send(message);
    }

    // A switch supersedes a pending check. Fcitx reports the most recently focused input context.
    const auto id = ++input_method_request_;
    checking_input_method_ = true;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(fcitxCall(QStringLiteral("CurrentInputMethod")), 2'000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, id, window, switchToModernIme] {
        watcher->deleteLater();
        if (id != input_method_request_) return;
        checking_input_method_ = false;
        if (!connected() || window != QGuiApplication::focusWindow()) return;
        const bool active = watcher->reply().arguments().value(0).toString() == QStringLiteral("modernime");
        if (switchToModernIme && !active) {
            emit notification(tr("未能自动切换，请在 Fcitx5 菜单中选择 Modern 输入法。"), true);
        }
        const auto key = QStringLiteral("fcitx_active");
        if (diagnostics_.value(key) == active) return;
        diagnostics_.insert(key, active);
        emit statusChanged();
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
                             "voice_worker_running", "selected_microphone_available", "selected_model_available"}) {
        const auto key = QString::fromLatin1(name);
        const auto value = diagnostics_.value(key);
        if (value.typeId() == QMetaType::Bool) report.insert(key, value.toBool());
    }
    QGuiApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(report).toJson()));
    emit notification(tr("已复制诊断摘要，不含路径、设备名或输入内容。"));
}

void SettingsController::watchServices() {
    auto bus = QDBusConnection::sessionBus();
    auto *watcher = new QDBusServiceWatcher(serviceName, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    watcher->addWatchedService(fcitxName);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &name, const QString &oldOwner, const QString &newOwner) {
                if (name == fcitxName) return onFcitxChanged();
                if (!oldOwner.isEmpty()) disconnectService();
                if (!newOwner.isEmpty() && !refreshing_) refresh();
            });
    bus.connect(serviceName, servicePath, serviceName, QStringLiteral("ConfigChanged"),
                this, SLOT(syncConfig(qulonglong,QString)));
    bus.connect(serviceName, servicePath, serviceName, QStringLiteral("LexiconChanged"),
                this, SLOT(onLexiconChanged()));
    bus.connect(serviceName, servicePath, serviceName, QStringLiteral("DictionariesChanged"),
                this, SLOT(refreshDictionaries()));
    bus.connect(fcitxName, QStringLiteral("/controller"), fcitxController, QStringLiteral("InputMethodGroupsChanged"),
                this, SLOT(onFcitxChanged()));
}

void SettingsController::disconnectService() {
    ++connection_epoch_;
    ++input_method_request_;
    checking_input_method_ = false;
    refreshing_ = false;
    config_.clear();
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
        emit savingChanged();
        if (!reply.isValid()) {
            emit notification(tr("服务没有响应，请刷新后核对修改是否生效。"), true);
            refresh();
        }
        done(reply);
    }, 15'000);
}

} // namespace modernime
