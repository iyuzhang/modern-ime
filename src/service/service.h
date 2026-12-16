#pragma once

#include "contracts/contracts.h"
#include "contracts/xdg.h"
#include "language-core/lexicon_store.h"

#include <QObject>
#include <QProcess>
#include <QHash>
#include <QTimer>

namespace modernime {

class Service final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.modernime.Service1")
public:
    explicit Service(QObject *parent = nullptr);

public slots:
    QString GetConfig();
    bool UpdateConfig(const QString &serialized);
    QString ListLexemes(const QString &query);
    QString UpsertLexeme(const QString &serialized);
    bool DeleteLexeme(qlonglong id);
    bool ClearLearned();
    bool RecordSelection(const QString &reading, const QString &output);
    bool RecordInputPreference(const QString &token, const QString &scope, bool literal);
    bool RecordCommit(const QString &reading, const QString &output, const QString &scope, bool literal);
    bool RecordCommitV2(const QString &reading, const QString &output, const QString &scope,
                        bool literal, bool recordLexeme, double baseWeight);
    bool PenalizeLexeme(const QString &reading, const QString &output);
    bool ForgetCandidate(const QString &reading, const QString &output);
    QString ListDictionaries();
    bool ReloadDictionaries();
    bool DeleteDictionary(const QString &name);
    QString ExportLexicon();
    bool ImportLexicon(const QString &serialized);
    QString Diagnostics();
    QString ListMicrophones();
    QString ListVoiceModels();
    bool RepairFcitx();
    bool StartVoice(const QString &sessionId, qulonglong focusGeneration);
    bool StopVoice(const QString &sessionId);
    bool CancelVoice(const QString &sessionId);
    QString GetVoiceResult(const QString &sessionId);
    void Shutdown();

signals:
    void ConfigChanged(qulonglong version, const QString &serialized);
    void LexiconChanged();
    void LearnedCleared();
    void DictionariesChanged();
    void VoiceUpdated(const QString &serialized);

private slots:
    void prewarmVoiceWorker();
    void onVoiceWorkerFinished(int exitCode, QProcess::ExitStatus status);
    void onVoiceEvent(const QString &serialized);

private:
    bool loadConfig();
    bool saveConfig(ConfigSnapshot updated);
    bool ensureVoiceWorker();
    void refreshVoiceHotwords();
    void restartVoiceWorkerForModelConfig();
    bool selectedMicrophoneAvailable() const;
    bool validHotkeys(const ConfigSnapshot &config) const;
    void publishVoiceEvent(const VoiceEvent &event);
    QString lexemeJson(const Lexeme &lexeme) const;
    XdgPaths paths_;
    LexiconStore lexicon_;
    ConfigSnapshot config_;
    QProcess voice_worker_;
    QTimer voice_hotword_refresh_timer_;
    QString voice_worker_source_;
    QString voice_worker_model_;
    QHash<QString, QString> voice_results_;
};

} // namespace modernime
