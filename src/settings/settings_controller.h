#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QUrl>
#include <QVariant>

#include <functional>

namespace modernime {

class SettingsController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap config READ config NOTIFY configChanged)
    Q_PROPERTY(QVariantMap previewConfig READ previewConfig NOTIFY configChanged)
    Q_PROPERTY(bool adjusting READ adjusting NOTIFY savingChanged)
    Q_PROPERTY(QVariantMap fcitxChoice READ fcitxChoice NOTIFY statusChanged)
    Q_PROPERTY(QVariantMap diagnostics READ diagnostics NOTIFY statusChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY statusChanged)
    Q_PROPERTY(bool wayland READ wayland CONSTANT)
    Q_PROPERTY(bool sourceProtectionNeeded READ sourceProtectionNeeded NOTIFY statusChanged)
    Q_PROPERTY(bool canUndoSourceProtection READ canUndoSourceProtection NOTIFY statusChanged)
    Q_PROPERTY(QString loginState READ loginState NOTIFY statusChanged)
    Q_PROPERTY(QString desktopSetup READ desktopSetup NOTIFY statusChanged)
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY statusChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    Q_PROPERTY(QVariantList lexemes READ lexemes NOTIFY lexemesChanged)
    Q_PROPERTY(QVariantList microphones READ microphones NOTIFY voiceChanged)
    Q_PROPERTY(QVariantList voiceModels READ voiceModels NOTIFY voiceChanged)
    Q_PROPERTY(QVariantList dictionaries READ dictionaries NOTIFY dictionariesChanged)
    Q_PROPERTY(QString userDictDir READ userDictDir NOTIFY dictionariesChanged)
    Q_PROPERTY(QString backupPath READ backupPath CONSTANT)
    Q_PROPERTY(bool downloadsEnabled READ downloadsEnabled CONSTANT)
    Q_PROPERTY(bool voiceDownloadsEnabled READ voiceDownloadsEnabled CONSTANT)
    Q_PROPERTY(bool voiceModelInstallRunning READ voiceModelInstallRunning NOTIFY voiceModelInstallChanged)
    Q_PROPERTY(QString voiceModelInstallStatus READ voiceModelInstallStatus NOTIFY voiceModelInstallChanged)
    Q_PROPERTY(bool voiceModelInstallFailed READ voiceModelInstallFailed NOTIFY voiceModelInstallChanged)
    Q_PROPERTY(bool dictInstallRunning READ dictInstallRunning NOTIFY dictInstallChanged)
    Q_PROPERTY(QString dictInstallStatus READ dictInstallStatus NOTIFY dictInstallChanged)
    Q_PROPERTY(bool dictInstallFailed READ dictInstallFailed NOTIFY dictInstallChanged)

public:
    explicit SettingsController(const QString &installerDirectory, QObject *parent = nullptr);
    ~SettingsController() override;
    QVariantMap config() const;
    QVariantMap previewConfig() const;
    bool adjusting() const;
    QVariantMap diagnostics() const;
    QVariantMap fcitxChoice() const;
    bool connected() const;
    bool wayland() const;
    bool sourceProtectionNeeded() const;
    bool canUndoSourceProtection() const;
    QString desktopSetup() const;
    QString loginState() const;
    void retranslate();
    bool downloadsEnabled() const;
    bool voiceDownloadsEnabled() const;
    bool refreshing() const;
    bool saving() const;
    QVariantList lexemes() const;
    QVariantList microphones() const;
    QVariantList voiceModels() const;
    QVariantList dictionaries() const;
    QString userDictDir() const;
    QString backupPath() const;
    bool voiceModelInstallRunning() const;
    QString voiceModelInstallStatus() const;
    bool voiceModelInstallFailed() const;
    bool dictInstallRunning() const;
    QString dictInstallStatus() const;
    bool dictInstallFailed() const;

public slots:
    void refresh();
    void refreshVoice();
    void saveConfig(const QVariantMap &updates);
    void adjustConfig(const QVariantMap &updates);
    bool protectInputSources();
    bool undoSourceProtection();
    bool startFcitx();
    void setLoginEnabled(bool enabled);
    void openDesktopSetup();
    void repairFcitx();
    void applyFcitxChoice(const QVariantMap &choice);
    void switchForTyping();
    void checkInputMethod();
    QString formatHotkey(const QString &key) const;
    QString hotkeyConflict(const QString &field, const QString &key, const QVariantMap &actionNames) const;
    QVariantMap exportFcitxTheme(const QVariantMap &theme);
    void openFcitxSettings();
    void copyDiagnostics();
    void searchLexemes(const QString &query);
    void addLexeme(const QString &reading, const QString &output, bool pinned);
    void deleteLexeme(qlonglong id, const QString &reading, const QString &output);
    void clearLearned();
    void exportLexiconToBackup();
    void importLexiconFromBackup();
    bool installVoiceModel(const QString &modelId);
    bool importVoiceModel(const QString &modelId, const QUrl &folder);
    bool installDictionary(const QString &packId);
    void stopVoiceModelInstall();
    void stopDictionaryInstall();
    void refreshDictionaries();
    void deleteDictionary(const QString &name, const QString &fileId);
    void reloadDictionaries();

signals:
    void configChanged();
    void configSaved(bool success, const QString &error);
    void statusChanged();
    void savingChanged();
    void voiceChanged();
    void lexiconUpdated();
    void lexemesChanged();
    void lexemeAdded();
    void dictionariesChanged();
    void notification(const QString &message, bool error = false);
    void installationFailed(bool voice, const QString &message);
    void voiceModelInstallChanged();
    void voiceModelInstallFinished(bool ok);
    void dictInstallChanged();

private slots:
    void syncConfig(qulonglong version, const QString &serialized);
    void onFcitxChanged();
    void onLexiconChanged();

private:
    using Completion = std::function<void(const QVariant &)>;
    enum class InstallState { Idle, Running, Stopping, Installed, Missing, LaunchFailed, Failed, ReloadFailed };
    struct Installer {
        QProcess process;
        QString progress;
        InstallState state = InstallState::Idle;
        int exitCode = 0;
        bool localImport = false;
        bool failed() const;
    };

    void finishConfigSave(const QVariant &reply, quint64 version);
    void watchServices();
    void queryInputMethod(bool switchToModernIme, bool allowRetry = true);
    void disconnectService();
    void refreshDiagnostics(quint64 requestId, int retries);
    void request(const QString &method, const QVariantList &args, Completion done, int timeout = 5'000);
    void submit(const QString &method, const QVariantList &args, Completion done);
    void changeLexicon(const QString &method, const QVariantList &args, const QString &success);
    bool startVoiceInstaller(const QString &modelId, const QString &directory);
    QString installerStatus(const Installer &installer) const;
    QString installError(bool voice, int code) const;
    QString installProgress(const QString &line, bool voice) const;
    void configureInstaller(Installer &installer, bool voice);
    void publishInstaller(const Installer &installer);
    void finishInstaller(Installer &installer, bool completed);
    bool startInstaller(Installer &installer, const QString &path, const QStringList &arguments);
    void stopInstaller(Installer &installer);

    const QString installer_directory_;
    QVariantMap config_;
    QVariantMap preview_;
    QVariantMap queued_;
    QVariantMap diagnostics_;
    QVariantMap previous_fcitx_preference_;
    bool refreshing_ = false;
    bool saving_ = false;
    quint64 connection_epoch_ = 0;
    quint64 refresh_request_ = 0;
    quint64 lexeme_request_ = 0;
    quint64 input_method_request_ = 0;
    bool checking_input_method_ = false;
    QVariantList lexemes_;
    QVariantList microphones_;
    QVariantList voice_models_;
    QVariantList dictionaries_;
    QString user_dict_dir_;
    Installer voice_installer_;
    Installer dict_installer_;
};

} // namespace modernime
