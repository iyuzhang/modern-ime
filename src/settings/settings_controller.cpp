#include "settings/settings_controller.h"

#include "contracts/xdg.h"

#include <QCoreApplication>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace modernime {
namespace {

QDBusInterface service() {
    return {QStringLiteral("org.modernime.Service1"),
            QStringLiteral("/org/modernime/Service1"),
            QStringLiteral("org.modernime.Service1")};
}

QString backupFilePath() {
    const auto paths = xdgPaths();
    ensureXdgDirectories(paths);
    return QString::fromStdString((paths.data / "lexicon-backup.json").string());
}

} // namespace

SettingsController::SettingsController(QObject *parent) : QObject(parent) {
    voice_model_installer_.setProcessChannelMode(QProcess::MergedChannels);
    connect(&voice_model_installer_, &QProcess::readyReadStandardOutput, this, [this] {
        const auto output = QString::fromUtf8(voice_model_installer_.readAllStandardOutput()).trimmed();
        if (!output.isEmpty()) {
            const auto lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            voice_model_install_status_ = lines.isEmpty() ? output : lines.constLast().trimmed();
            emit voiceModelInstallChanged();
        }
    });
    connect(&voice_model_installer_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        voice_model_install_status_ = QStringLiteral("无法启动语音模型安装程序：%1").arg(voice_model_installer_.errorString());
        emit voiceModelInstallChanged();
    });
    connect(&voice_model_installer_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
                const bool success = exitStatus == QProcess::NormalExit && exitCode == 0;
                voice_model_install_status_ = success
                    ? QStringLiteral("语音模型安装完成，可以选择本地语音模型了。")
                    : QStringLiteral("语音模型安装失败（退出码 %1），请检查网络连接后重试。").arg(exitCode);
                refresh();
                emit voiceModelInstallChanged();
                emit notification(voice_model_install_status_);
            });
    dict_installer_.setProcessChannelMode(QProcess::MergedChannels);
    connect(&dict_installer_, &QProcess::readyReadStandardOutput, this, [this] {
        const auto output = QString::fromUtf8(dict_installer_.readAllStandardOutput()).trimmed();
        if (!output.isEmpty()) {
            const auto lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            dict_install_status_ = lines.isEmpty() ? output : lines.constLast().trimmed();
            emit dictInstallChanged();
        }
    });
    connect(&dict_installer_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        dict_install_status_ = QStringLiteral("无法启动词库安装程序：%1").arg(dict_installer_.errorString());
        emit dictInstallChanged();
    });
    connect(&dict_installer_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
                const bool success = exitStatus == QProcess::NormalExit && exitCode == 0;
                if (success) {
                    service().call(QStringLiteral("ReloadDictionaries"));
                    dict_install_status_ = QStringLiteral("扩展词库安装完成，输入引擎已热重载生效。");
                } else {
                    dict_install_status_ = QStringLiteral("词库安装失败（退出码 %1），请检查网络连接后重试。").arg(exitCode);
                }
                refresh();
                emit dictInstallChanged();
                emit notification(dict_install_status_);
            });
    refresh();
}

QString SettingsController::configJson() const { return config_json_; }
QString SettingsController::diagnostics() const { return diagnostics_; }
QVariantList SettingsController::lexemes() const { return lexemes_; }
QVariantList SettingsController::microphones() const { return microphones_; }
QVariantList SettingsController::voiceModels() const { return voice_models_; }
QVariantList SettingsController::dictionaries() const { return dictionaries_; }
QString SettingsController::userDictDir() const { return user_dict_dir_; }
bool SettingsController::voiceModelInstallRunning() const { return voice_model_installer_.state() != QProcess::NotRunning; }
QString SettingsController::voiceModelInstallStatus() const { return voice_model_install_status_; }
bool SettingsController::dictInstallRunning() const { return dict_installer_.state() != QProcess::NotRunning; }
QString SettingsController::dictInstallStatus() const { return dict_install_status_; }

void SettingsController::refresh() {
    auto api = service();
    const auto config = api.call(QStringLiteral("GetConfig"));
    const auto diagnostics = api.call(QStringLiteral("Diagnostics"));
    const auto lexemes = api.call(QStringLiteral("ListLexemes"), lexeme_query_);
    const auto microphones = api.call(QStringLiteral("ListMicrophones"));
    const auto voiceModels = api.call(QStringLiteral("ListVoiceModels"));
    const auto dicts = api.call(QStringLiteral("ListDictionaries"));

    if (config.type() == QDBusMessage::ReplyMessage) config_json_ = config.arguments().at(0).toString();
    if (diagnostics.type() == QDBusMessage::ReplyMessage) diagnostics_ = diagnostics.arguments().at(0).toString();

    lexemes_.clear();
    if (lexemes.type() == QDBusMessage::ReplyMessage) {
        const auto object = QJsonDocument::fromJson(lexemes.arguments().at(0).toString().toUtf8()).object();
        for (const auto value : object.value(QStringLiteral("entries")).toArray()) {
            lexemes_.push_back(value.toObject().toVariantMap());
        }
    }

    microphones_.clear();
    if (microphones.type() == QDBusMessage::ReplyMessage) {
        for (const auto value : QJsonDocument::fromJson(microphones.arguments().at(0).toString().toUtf8()).array()) {
            microphones_.push_back(value.toObject().toVariantMap());
        }
    }

    voice_models_.clear();
    if (voiceModels.type() == QDBusMessage::ReplyMessage) {
        for (const auto value : QJsonDocument::fromJson(voiceModels.arguments().at(0).toString().toUtf8()).array()) {
            voice_models_.push_back(value.toObject().toVariantMap());
        }
    }

    dictionaries_.clear();
    user_dict_dir_ = QString::fromStdString((xdgPaths().data / "dicts").string());
    if (dicts.type() == QDBusMessage::ReplyMessage) {
        const auto object = QJsonDocument::fromJson(dicts.arguments().at(0).toString().toUtf8()).object();
        if (object.contains(QStringLiteral("user_dict_dir"))) {
            user_dict_dir_ = object.value(QStringLiteral("user_dict_dir")).toString();
        }
        for (const auto value : object.value(QStringLiteral("dictionaries")).toArray()) {
            dictionaries_.push_back(value.toObject().toVariantMap());
        }
    }
    emit changed();
}

void SettingsController::searchLexemes(const QString &query) {
    lexeme_query_ = query.trimmed();
    auto api = service();
    const auto lexemes = api.call(QStringLiteral("ListLexemes"), lexeme_query_);
    lexemes_.clear();
    if (lexemes.type() == QDBusMessage::ReplyMessage) {
        const auto object = QJsonDocument::fromJson(lexemes.arguments().at(0).toString().toUtf8()).object();
        for (const auto value : object.value(QStringLiteral("entries")).toArray()) {
            lexemes_.push_back(value.toObject().toVariantMap());
        }
    }
    emit changed();
}

bool SettingsController::saveConfig(const QString &serialized) {
    auto api = service();
    const auto reply = api.call(QStringLiteral("UpdateConfig"), serialized);
    const bool result = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().at(0).toBool();
    if (result) {
        refresh();
        emit notification(QStringLiteral("设置已保存，输入引擎已重载"));
    } else {
        emit notification(QStringLiteral("未保存：服务不可用，或快捷键无效/重复"));
    }
    return result;
}

bool SettingsController::addLexeme(const QString &reading, const QString &output, bool pinned) {
    const auto input = QJsonDocument(QJsonObject{{QStringLiteral("reading"), reading},
                                                 {QStringLiteral("output"), output},
                                                 {QStringLiteral("pinned"), pinned},
                                                 {QStringLiteral("kind"), QStringLiteral("manual")}})
                           .toJson(QJsonDocument::Compact);
    auto reply = service().call(QStringLiteral("UpsertLexeme"), QString::fromUtf8(input));
    const bool result = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().at(0).toString().isEmpty();
    if (result) refresh();
    return result;
}

bool SettingsController::deleteLexeme(qlonglong id) {
    auto reply = service().call(QStringLiteral("DeleteLexeme"), id);
    const bool result = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().at(0).toBool();
    if (result) refresh();
    return result;
}

bool SettingsController::clearLearned() {
    auto reply = service().call(QStringLiteral("ClearLearned"));
    const bool result = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().at(0).toBool();
    if (result) refresh();
    return result;
}

QString SettingsController::exportLexicon() {
    auto reply = service().call(QStringLiteral("ExportLexicon"));
    return reply.type() == QDBusMessage::ReplyMessage ? reply.arguments().at(0).toString() : QString{};
}

bool SettingsController::importLexicon(const QString &serialized) {
    auto reply = service().call(QStringLiteral("ImportLexicon"), serialized);
    const bool result = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().at(0).toBool();
    if (result) refresh();
    return result;
}

bool SettingsController::exportLexiconToBackup() {
    const auto payload = exportLexicon();
    if (payload.isEmpty()) {
        emit notification(QStringLiteral("导出失败：无法读取个人词库"));
        return false;
    }
    const auto path = backupFilePath();
    QSaveFile file(path);
    const auto bytes = payload.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        emit notification(QStringLiteral("导出失败：无法写入备份文件"));
        return false;
    }
    emit notification(QStringLiteral("已导出个人词库到 %1").arg(path));
    return true;
}

bool SettingsController::importLexiconFromBackup() {
    const auto path = backupFilePath();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit notification(QStringLiteral("导入失败：未找到 %1").arg(path));
        return false;
    }
    const bool ok = importLexicon(QString::fromUtf8(file.readAll()));
    emit notification(ok ? QStringLiteral("已从 %1 导入词库").arg(path)
                         : QStringLiteral("导入失败：备份文件格式无效"));
    return ok;
}

bool SettingsController::repairFcitx() {
    auto reply = service().call(QStringLiteral("RepairFcitx"));
    const bool result = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().at(0).toBool();
    emit notification(result ? QStringLiteral("已将 Modern IME 加回当前 Fcitx 组")
                             : QStringLiteral("修复失败；请在诊断页查看状态"));
    return result;
}

bool SettingsController::installVoiceModel() {
    if (voice_model_installer_.state() != QProcess::NotRunning) return false;
    const auto installer = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                  QStringLiteral("modern-ime/install-voice-model.sh"),
                                                  QStandardPaths::LocateFile);
    if (installer.isEmpty()) {
        voice_model_install_status_ = QStringLiteral("未找到语音模型安装程序，请重新安装 Modern IME。");
        emit voiceModelInstallChanged();
        return false;
    }
    voice_model_install_status_ = QStringLiteral("正在准备下载离线语音运行时和模型…");
    emit voiceModelInstallChanged();
    voice_model_installer_.start(installer, {});
    return true;
}

bool SettingsController::installDictionary(const QString &packId) {
    if (dict_installer_.state() != QProcess::NotRunning) return false;
    const auto installer = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                  QStringLiteral("modern-ime/install-dictionary.sh"),
                                                  QStandardPaths::LocateFile);
    if (installer.isEmpty()) {
        dict_install_status_ = QStringLiteral("未找到词库安装程序，请重新安装 Modern IME。");
        emit dictInstallChanged();
        return false;
    }
    dict_install_status_ = QStringLiteral("正在准备下载并校验开源扩展词库 (%1)…").arg(packId);
    emit dictInstallChanged();
    dict_installer_.start(installer, {packId});
    return true;
}

bool SettingsController::deleteDictionary(const QString &name) {
    auto reply = service().call(QStringLiteral("DeleteDictionary"), name);
    const bool result = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().at(0).toBool();
    if (result) {
        refresh();
        emit notification(QStringLiteral("已移除扩展词库 %1，引擎已热重载").arg(name));
    }
    return result;
}

bool SettingsController::reloadDictionaries() {
    auto reply = service().call(QStringLiteral("ReloadDictionaries"));
    const bool result = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().at(0).toBool();
    if (result) {
        refresh();
        emit notification(QStringLiteral("已重新扫描并热重载所有扩展词库"));
    }
    return result;
}

} // namespace modernime
