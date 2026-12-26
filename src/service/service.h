#pragma once

#include "contracts/contracts.h"
#include "contracts/xdg.h"
#include "language-core/lexicon_store.h"

#include <QObject>
#include <QProcess>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QJsonObject>
#include <QTimer>

namespace modernime {

class Service final : public QObject, protected QDBusContext {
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
    bool DeleteLexemeIfMatches(qlonglong id, const QString &reading, const QString &output);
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
    bool DeleteDictionaryIfMatches(const QString &name, const QString &fileId);
    QString ExportLexicon();
    bool ImportLexicon(const QString &serialized);
    QString Diagnostics();
    QString ListMicrophones();
    QString ListVoiceModels();
    bool ReloadVoiceModels();
    bool RepairFcitx();
    bool RepairFcitxPreservingLayout();
    bool SetFcitxPreference(const QString &owner, const QString &group, const QString &expected,
                            const QString &target, bool protectLayout);
    bool StartVoice(const QString &sessionId, qulonglong focusGeneration);
    bool StartVoiceForInputPanel(const QString &sessionId, qulonglong focusGeneration);
    bool StopVoice(const QString &sessionId);
    bool CancelVoice(const QString &sessionId);
    QString GetVoiceResult(const QString &sessionId);
    void Shutdown();

signals:
    void ConfigChanged(qulonglong version, const QString &serialized);
    void CommitApplied();
    void LexiconChanged();
    void LearnedCleared();
    void DictionariesChanged();
    void VoiceUpdated(const QString &serialized);

private slots:
    void prewarmVoiceWorker();
    void onVoiceWorkerFinished(int exitCode, QProcess::ExitStatus status);
    void onVoiceEvent(const QString &serialized);

private:
    bool removeLexeme(qlonglong id, std::optional<LexemeIdentity> expected);
    bool loadConfig();
    bool configFileMatches() const;
    bool saveConfig(ConfigSnapshot updated);
    bool startVoice(const QString &sessionId, qulonglong focusGeneration, bool inputPanel);
    void initializeVoice();
    bool ensureVoiceWorker();
    void workerReady();
    void stopWorker();
    void sendStart();
    void cancelSession();
    void resetSession();
    bool ownsSession(const QString &id) const;
    void failSession(ErrorCode code);
    QJsonObject voiceWorkerStatus() const;
    bool refreshVoiceHotwords();
    void restartVoiceWorkerForModelConfig();
    bool selectedMicrophoneAvailable() const;
    void publishVoiceEvent(const VoiceEvent &event);
    QString lexemeJson(const Lexeme &lexeme) const;
    XdgPaths paths_;
    LexiconStore lexicon_;
    ConfigSnapshot config_;
    QByteArray config_source_;
    bool config_healthy_ = false;
    bool shortcuts_reset_ = false;
    QProcess voice_worker_;
    QTimer voice_hotword_refresh_timer_;
    QDBusServiceWatcher voice_client_watcher_;
    QDBusServiceWatcher voice_worker_watcher_;
    QTimer voice_start_timer_;
    QTimer voice_expiry_timer_;
    QString worker_owner_;
    struct VoiceSession {
        QString owner;
        QString id;
        qulonglong generation = 0;
        QString result;
        bool input_panel = false;
        bool format_numbers = true;
        std::optional<QDBusMessage> pending_start;

        bool active() const { return !id.isEmpty() && result.isEmpty(); }
    } voice_;
    bool worker_reload_pending_ = false;
};

} // namespace modernime
