#include "settings/settings_controller.h"

#include "contracts/voice_model.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace modernime {
namespace {

struct VoiceDownload {
    const char *id;
    const char *variant;
    int downloadMb;
};

constexpr VoiceDownload downloads[]{
    {kLargeVoiceModel, "large", 250},
    {kSmallVoiceModel, "small", 121},
};

} // namespace

bool SettingsController::downloadsEnabled() const { return !installer_directory_.isEmpty(); }

bool SettingsController::voiceDownloadsEnabled() const {
#if defined(Q_PROCESSOR_X86_64) || (defined(Q_PROCESSOR_ARM_64) && Q_BYTE_ORDER == Q_LITTLE_ENDIAN)
    return downloadsEnabled();
#else
    return false;
#endif
}

QVariantList SettingsController::voiceModels() const {
    QSet<QString> installed;
    for (const auto &entry : voice_models_) installed.insert(entry.toMap().value(QStringLiteral("id")).toString());

    QVariantList models;
    for (const auto &download : downloads) {
        const auto id = QString::fromLatin1(download.id);
        const bool small = id == QString::fromLatin1(kSmallVoiceModel);
        const bool available = installed.remove(id);
        if (!available && !voiceDownloadsEnabled()) continue;
        const auto name = small ? tr("普通话轻量版") : tr("普通话大模型");
        const auto description = small ? tr("WenetSpeech Small · 内存占用较低。")
                                       : tr("WenetSpeech Large · 适合优先考虑准确率的用户。");
        const auto status = available ? tr("已安装") : tr("首次约 %1 MB").arg(download.downloadMb);
        const auto url = QStringLiteral("https://huggingface.co/k2-fsa/icefall-asr-zipformer-wenetspeech-streaming-%1")
                             .arg(QString::fromLatin1(download.variant));
        models.append(QVariantMap{{QStringLiteral("id"), id},
                                  {QStringLiteral("name"), name},
                                  {QStringLiteral("label"), tr("%1 · %2").arg(name, status)},
                                  {QStringLiteral("description"), description},
                                  {QStringLiteral("installed"), available},
                                  {QStringLiteral("downloadMb"), download.downloadMb},
                                  {QStringLiteral("sourceUrl"), voiceDownloadsEnabled() ? url : QString{}}});
    }

    // Preserve the service's directory order. Never offer a download from a local manifest.
    for (const auto &entry : voice_models_) {
        const auto id = entry.toMap().value(QStringLiteral("id")).toString();
        if (!installed.contains(id)) continue;
        models.append(QVariantMap{{QStringLiteral("id"), id},
                                  {QStringLiteral("name"), id},
                                  {QStringLiteral("label"), tr("%1 · 本地模型").arg(id)},
                                  {QStringLiteral("description"), tr("手动安装的本地语音模型。")},
                                  {QStringLiteral("installed"), true}});
    }
    return models;
}

bool SettingsController::voiceModelInstallRunning() const { return voice_installer_.process.state() != QProcess::NotRunning; }
QString SettingsController::voiceModelInstallStatus() const { return installerStatus(voice_installer_); }
bool SettingsController::voiceModelInstallFailed() const { return voice_installer_.failed(); }
bool SettingsController::dictInstallRunning() const { return dict_installer_.process.state() != QProcess::NotRunning; }
QString SettingsController::dictInstallStatus() const { return installerStatus(dict_installer_); }
bool SettingsController::dictInstallFailed() const { return dict_installer_.failed(); }

bool SettingsController::installVoiceModel(const QString &modelId) {
    return startVoiceInstaller(modelId, {});
}

bool SettingsController::importVoiceModel(const QString &modelId, const QUrl &folder) {
    const auto path = folder.toLocalFile();
    if (!folder.isLocalFile() || !folder.authority().isEmpty() || folder.hasQuery() || folder.hasFragment() ||
        !QDir::isAbsolutePath(path) || path.contains(QChar::Null)) {
        emit notification(tr("请选择本机或移动存储设备上的语音组件文件夹。"), true);
        return false;
    }
    return startVoiceInstaller(modelId, path);
}

bool SettingsController::startVoiceInstaller(const QString &modelId, const QString &directory) {
    if (!voiceDownloadsEnabled()) return false;
    const auto path = installer_directory_ + QStringLiteral("/install-voice-model.sh");
    for (const auto &download : downloads) {
        if (modelId != QString::fromLatin1(download.id)) continue;
        QStringList args{QString::fromLatin1(download.variant)};
        if (!directory.isEmpty()) args << QStringLiteral("--from-dir") << directory;
        return startInstaller(voice_installer_, path, args);
    }
    return false;
}

bool SettingsController::installDictionary(const QString &packId) {
    if (!downloadsEnabled()) return false;
    const auto path = installer_directory_ + QStringLiteral("/install-dictionary.sh");
    return startInstaller(dict_installer_, path, {packId});
}

void SettingsController::stopVoiceModelInstall() { stopInstaller(voice_installer_); }
void SettingsController::stopDictionaryInstall() { stopInstaller(dict_installer_); }

bool SettingsController::Installer::failed() const {
    return state == InstallState::Missing || state == InstallState::LaunchFailed ||
           state == InstallState::Failed || state == InstallState::ReloadFailed;
}

QString SettingsController::installerStatus(const Installer &installer) const {
    const bool voice = &installer == &voice_installer_;
    switch (installer.state) {
    case InstallState::Idle: return {};
    case InstallState::Running:
        if (installer.localImport && installer.progress.isEmpty()) return tr("正在检查离线文件…");
        return installProgress(installer.progress, voice);
    case InstallState::Stopping: return tr("正在停止安装…");
    case InstallState::Installed:
        return voice ? tr("语音组件已通过校验。请确认使用的模型和麦克风。") : tr("扩展词库安装完成。");
    case InstallState::Missing: return tr("未找到安装程序，请重新安装 Modern IME。");
    case InstallState::LaunchFailed: return tr("无法启动安装程序，请检查文件权限或重新安装 Modern IME。");
    case InstallState::Failed:
        if (installer.localImport && installer.exitCode == 4)
            return tr("文件缺失或未通过校验。请确认所选模型、电脑架构和准备工具的版本都匹配。");
        return installError(voice, installer.exitCode);
    case InstallState::ReloadFailed:
        return voice ? tr("模型已安装，但未能通知服务。请重启本地服务后刷新。")
                     : tr("词库已安装，但未能通知输入法。请点击「重新加载」。");
    }
    return {};
}

QString SettingsController::installError(bool voice, int code) const {
    const auto resource = voice ? tr("语音模型") : tr("扩展词库");
    if (code == 2 && voice) return tr("语音模型安装失败。当前运行时只支持 x86_64 和 ARM64。");
    if (code == 3) return tr("%1正在其他窗口中安装，请稍后再试。").arg(resource);
    if (code == 4) return tr("%1未通过完整性校验，未启用本次下载。请重新下载。").arg(resource);
    if (code == 23 || code == 5) return tr("%1写入失败，请检查磁盘空间和目录权限。").arg(resource);
    if (code == 6 || code == 7 || code == 22 || code == 28) {
        if (voice) return tr("下载失败。请检查能否访问 GitHub 和 Hugging Face 后重试。");
        return tr("%1下载失败，请检查网络和 GitHub 连接后重试。").arg(resource);
    }
    return tr("%1安装失败（退出码 %2）。请检查网络、磁盘空间及文件校验结果。").arg(resource).arg(code);
}

QString SettingsController::installProgress(const QString &line, bool voice) const {
    if (line.isEmpty()) return tr("正在下载并校验…");
    QString component;
    if (voice) {
        if (line.startsWith(QStringLiteral("1/4 "))) component = tr("1/4 语音运行时");
        else if (line.startsWith(QStringLiteral("2/4 "))) component = tr("2/4 普通话识别模型");
        else if (line.startsWith(QStringLiteral("3/4 "))) component = tr("3/4 语音活动检测模型");
        else if (line.startsWith(QStringLiteral("4/4 "))) component = tr("4/4 中英文标点模型");
        else component = tr("语音模型");
        if (line.contains(QStringLiteral(" · encoder.int8.onnx · "))) component = tr("2/4 识别模型 · 编码器");
        else if (line.contains(QStringLiteral(" · decoder.onnx · "))) component = tr("2/4 识别模型 · 解码器");
        else if (line.contains(QStringLiteral(" · joiner.int8.onnx · "))) component = tr("2/4 识别模型 · 联合网络");
        else if (line.contains(QStringLiteral(" · tokens.txt · "))) component = tr("2/4 识别模型 · 词表");
    } else {
        if (line.contains(QStringLiteral("中文维基百科"))) component = tr("中文维基百科");
        else if (line.contains(QStringLiteral("网络热词"))) component = tr("中文网络热词");
        else if (line.contains(QStringLiteral("萌娘百科"))) component = tr("萌娘百科词库");
        else component = tr("扩展词库");
    }
    if (line.contains(QStringLiteral("正在校验本地"))) return tr("%1 · 正在校验本地文件…").arg(component);
    if (line.contains(QStringLiteral("正在校验"))) return tr("%1 · 正在校验下载内容…").arg(component);
    if (line.contains(QStringLiteral("正在解压"))) return tr("%1 · 正在解压…").arg(component);
    static const QRegularExpression percent(QStringLiteral("(\\d{1,3})%$"));
    const auto match = percent.match(line);
    if (match.hasMatch() && match.captured(1).toInt() <= 100) {
        return tr("%1 · 正在下载 %2%").arg(component, match.captured(1));
    }
    return tr("%1 · 正在下载…").arg(component);
}

void SettingsController::configureInstaller(Installer &installer, bool voice) {
    auto &process = installer.process;
    process.setStandardErrorFile(QProcess::nullDevice());
    connect(&process, &QProcess::stateChanged, this, [this, &installer] { publishInstaller(installer); });
    connect(&process, &QProcess::started, this, [&installer] {
        if (installer.state == InstallState::Stopping) installer.process.terminate();
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this, &installer] {
        while (installer.process.canReadLine()) {
            const auto line = QString::fromUtf8(installer.process.readLine()).trimmed();
            if (installer.state != InstallState::Running || line.size() > 100 ||
                !(line.startsWith(QStringLiteral("正在")) || line.contains(QStringLiteral(" · 正在")))) continue;
            installer.progress = line;
            publishInstaller(installer);
        }
    });
    connect(&process, &QProcess::errorOccurred, this, [this, &installer, voice](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        installer.state = InstallState::LaunchFailed;
        publishInstaller(installer);
        if (voice) emit voiceModelInstallFinished(false);
    });
    connect(&process, &QProcess::finished, this, [this, &installer](int code, QProcess::ExitStatus exit) {
        installer.exitCode = code;
        finishInstaller(installer, exit == QProcess::NormalExit && code == 0);
    });
}

void SettingsController::publishInstaller(const Installer &installer) {
    const bool voice = &installer == &voice_installer_;
    if (voice) emit voiceModelInstallChanged();
    else emit dictInstallChanged();
    if (installer.failed()) emit installationFailed(voice, installerStatus(installer));
}

void SettingsController::finishInstaller(Installer &installer, bool completed) {
    const bool voice = &installer == &voice_installer_;
    if (voice) emit voiceModelInstallFinished(completed);
    if (installer.state == InstallState::Stopping && !completed) {
        installer.state = InstallState::Idle;
        publishInstaller(installer);
        emit notification(voice ? tr("已停止安装语音模型。") : tr("已停止安装扩展词库。"));
        return;
    }
    installer.state = completed ? InstallState::Installed : InstallState::Failed;
    publishInstaller(installer);
    if (completed) emit notification(installerStatus(installer));
    if (!completed || !connected()) return;
    const auto method = voice ? QStringLiteral("ReloadVoiceModels") : QStringLiteral("ReloadDictionaries");
    request(method, {}, [this, &installer, voice](const QVariant &reply) {
        if (voice) {
            refreshVoice();
            refresh();
        }
        if (reply.toBool() || installer.state != InstallState::Installed) return;
        installer.state = InstallState::ReloadFailed;
        publishInstaller(installer);
    });
}

bool SettingsController::startInstaller(Installer &installer, const QString &path, const QStringList &arguments) {
    if (installer.process.state() != QProcess::NotRunning) return false;
    const QFileInfo script(path);
    if (!script.isAbsolute() || !script.isFile() || !script.isExecutable() || script.isSymLink()) {
        installer.state = InstallState::Missing;
        publishInstaller(installer);
        return false;
    }
    installer.localImport = arguments.contains(QStringLiteral("--from-dir"));
    installer.state = InstallState::Running;
    installer.progress.clear();
    installer.process.start(path, arguments);
    return true;
}

void SettingsController::stopInstaller(Installer &installer) {
    if (installer.process.state() == QProcess::NotRunning || installer.state != InstallState::Running) return;
    installer.state = InstallState::Stopping;
    publishInstaller(installer);
    if (installer.process.state() == QProcess::Running) installer.process.terminate();
}

} // namespace modernime
