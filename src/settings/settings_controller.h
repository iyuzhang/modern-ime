#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QVariantList>

namespace modernime {

class SettingsController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString configJson READ configJson NOTIFY changed)
    Q_PROPERTY(QString diagnostics READ diagnostics NOTIFY changed)
    Q_PROPERTY(QVariantList lexemes READ lexemes NOTIFY changed)
    Q_PROPERTY(QVariantList microphones READ microphones NOTIFY changed)
    Q_PROPERTY(QVariantList voiceModels READ voiceModels NOTIFY changed)
    Q_PROPERTY(QVariantList dictionaries READ dictionaries NOTIFY changed)
    Q_PROPERTY(QString userDictDir READ userDictDir NOTIFY changed)
    Q_PROPERTY(bool voiceModelInstallRunning READ voiceModelInstallRunning NOTIFY voiceModelInstallChanged)
    Q_PROPERTY(QString voiceModelInstallStatus READ voiceModelInstallStatus NOTIFY voiceModelInstallChanged)
    Q_PROPERTY(bool dictInstallRunning READ dictInstallRunning NOTIFY dictInstallChanged)
    Q_PROPERTY(QString dictInstallStatus READ dictInstallStatus NOTIFY dictInstallChanged)

public:
    explicit SettingsController(QObject *parent = nullptr);
    QString configJson() const;
    QString diagnostics() const;
    QVariantList lexemes() const;
    QVariantList microphones() const;
    QVariantList voiceModels() const;
    QVariantList dictionaries() const;
    QString userDictDir() const;
    bool voiceModelInstallRunning() const;
    QString voiceModelInstallStatus() const;
    bool dictInstallRunning() const;
    QString dictInstallStatus() const;

public slots:
    void refresh();
    void searchLexemes(const QString &query);
    bool saveConfig(const QString &serialized);
    bool addLexeme(const QString &reading, const QString &output, bool pinned);
    bool deleteLexeme(qlonglong id);
    bool clearLearned();
    QString exportLexicon();
    bool importLexicon(const QString &serialized);
    bool exportLexiconToBackup();
    bool importLexiconFromBackup();
    bool repairFcitx();
    bool installVoiceModel();
    bool installDictionary(const QString &packId);
    bool deleteDictionary(const QString &name);
    bool reloadDictionaries();

signals:
    void changed();
    void notification(const QString &message);
    void voiceModelInstallChanged();
    void dictInstallChanged();

private:
    QString config_json_;
    QString diagnostics_;
    QString lexeme_query_;
    QVariantList lexemes_;
    QVariantList microphones_;
    QVariantList voice_models_;
    QVariantList dictionaries_;
    QString user_dict_dir_;
    QProcess voice_model_installer_;
    QString voice_model_install_status_;
    QProcess dict_installer_;
    QString dict_install_status_;
};

} // namespace modernime
