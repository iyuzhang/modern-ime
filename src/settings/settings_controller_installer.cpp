#include "settings/settings_controller.h"

#include <QStandardPaths>

namespace modernime {
namespace {

QString installError(bool voice, int code) {
    const auto resource = voice ? QStringLiteral("语音模型") : QStringLiteral("扩展词库");
    if (code == 2 && voice) return QStringLiteral("语音模型安装失败。当前运行时需要 x86_64 系统。");
    if (code == 3) return resource + QStringLiteral("正在其他窗口中安装，请稍后再试。");
    if (code == 4) return resource + QStringLiteral("未通过完整性校验，未启用本次下载。请重新下载。");
    if (code == 23 || code == 5) return resource + QStringLiteral("写入失败，请检查磁盘空间和目录权限。");
    if (code == 6 || code == 7 || code == 22 || code == 28) {
        return resource + QStringLiteral("下载失败，请检查网络和 GitHub 连接后重试。");
    }
    return resource + QStringLiteral("安装失败（退出码 %1）。请检查网络、磁盘空间及文件校验结果。").arg(code);
}

} // namespace

bool SettingsController::voiceModelInstallRunning() const { return voice_installer_.process.state() != QProcess::NotRunning; }
QString SettingsController::voiceModelInstallStatus() const { return voice_installer_.status; }
bool SettingsController::voiceModelInstallFailed() const { return voice_installer_.failed; }
bool SettingsController::dictInstallRunning() const { return dict_installer_.process.state() != QProcess::NotRunning; }
QString SettingsController::dictInstallStatus() const { return dict_installer_.status; }
bool SettingsController::dictInstallFailed() const { return dict_installer_.failed; }

bool SettingsController::installVoiceModel() {
    return startInstaller(voice_installer_, QStringLiteral("modern-ime/install-voice-model.sh"), {});
}

bool SettingsController::installDictionary(const QString &packId) {
    return startInstaller(dict_installer_, QStringLiteral("modern-ime/install-dictionary.sh"), {packId});
}

void SettingsController::stopVoiceModelInstall() { stopInstaller(voice_installer_); }
void SettingsController::stopDictionaryInstall() { stopInstaller(dict_installer_); }

void SettingsController::configureInstaller(Installer &installer, bool voice) {
    const auto notify = [this, voice] {
        if (voice) emit voiceModelInstallChanged();
        else emit dictInstallChanged();
    };
    connect(&installer.process, &QProcess::stateChanged, this, notify);
    connect(&installer.process, &QProcess::started, this, [&installer] {
        if (installer.stopping) installer.process.terminate();
    });
    connect(&installer.process, &QProcess::readyReadStandardOutput, this, [&installer, notify] {
        while (installer.process.canReadLine()) {
            const auto line = QString::fromUtf8(installer.process.readLine()).trimmed();
            if (installer.stopping || line.size() > 100 ||
                !(line.startsWith(QStringLiteral("正在")) || line.contains(QStringLiteral(" · 正在")))) continue;
            installer.status = line;
            notify();
        }
    });
    installer.process.setStandardErrorFile(QProcess::nullDevice());
    connect(&installer.process, &QProcess::errorOccurred, this, [this, &installer, notify](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        installer.failed = true;
        installer.status = QStringLiteral("无法启动安装程序，请检查文件权限或重新安装 Modern IME。");
        notify();
        emit notification(installer.status, true);
    });
    connect(&installer.process, &QProcess::finished, this,
            [this, &installer, voice, notify](int code, QProcess::ExitStatus exit) {
                const bool completed = exit == QProcess::NormalExit && code == 0;
                const bool stopped = installer.stopping && !completed;
                installer.stopping = false;
                if (stopped) {
                    installer.status.clear();
                    notify();
                    emit notification(voice ? QStringLiteral("已停止安装语音模型。") : QStringLiteral("已停止安装扩展词库。"));
                    return;
                }
                installer.failed = !completed;
                if (installer.failed) {
                    installer.status = installError(voice, code);
                } else if (voice) {
                    installer.status = QStringLiteral("语音模型安装完成。请选择识别模型和麦克风。");
                } else {
                    installer.status = QStringLiteral("扩展词库安装完成。");
                }
                notify();
                emit notification(installer.status, installer.failed);
                if (installer.failed || !connected()) return;
                const auto method = voice ? QStringLiteral("ReloadVoiceModels") : QStringLiteral("ReloadDictionaries");
                request(method, {}, [this, &installer, voice, notify](const QVariant &reply) {
                    if (voice) {
                        refreshVoice();
                        refresh();
                    }
                    if (reply.toBool() || installer.process.state() != QProcess::NotRunning) return;
                    installer.failed = true;
                    installer.status = voice ? QStringLiteral("模型已安装，但未能通知服务。请重启本地服务后刷新。")
                                             : QStringLiteral("词库已安装，但未能通知输入法。请点击「重新加载」。");
                    notify();
                    emit notification(installer.status, true);
                });
            });
}

bool SettingsController::startInstaller(Installer &installer, const QString &script, const QStringList &arguments) {
    if (installer.process.state() != QProcess::NotRunning) return false;
    const auto path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, script, QStandardPaths::LocateFile);
    if (path.isEmpty()) {
        installer.failed = true;
        installer.status = QStringLiteral("未找到安装程序，请重新安装 Modern IME。");
        if (&installer == &voice_installer_) emit voiceModelInstallChanged();
        else emit dictInstallChanged();
        emit notification(installer.status, true);
        return false;
    }
    installer.stopping = false;
    installer.failed = false;
    installer.status = QStringLiteral("正在下载并校验…");
    installer.process.start(path, arguments);
    return true;
}

void SettingsController::stopInstaller(Installer &installer) {
    if (installer.process.state() == QProcess::NotRunning || installer.stopping) return;
    installer.stopping = true;
    installer.status = QStringLiteral("正在停止安装…");
    if (&installer == &voice_installer_) emit voiceModelInstallChanged();
    else emit dictInstallChanged();
    if (installer.process.state() == QProcess::Running) installer.process.terminate();
}

} // namespace modernime
