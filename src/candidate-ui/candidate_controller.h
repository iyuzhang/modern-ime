#pragma once
#include "contracts/contracts.h"
#include "shared/panel_text.h"
#include <QDBusContext>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QTimer>
#include <QVariantList>
#include <optional>
class QScreen;
namespace modernime {
class CandidateController final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.modernime.UI1")
    Q_PROPERTY(bool visible READ visible NOTIFY changed)
    Q_PROPERTY(QString preedit READ preedit NOTIFY changed)
    Q_PROPERTY(QString displayPreedit READ displayPreedit NOTIFY changed)
    Q_PROPERTY(bool editingPreedit READ editingPreedit NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QString digitHint READ digitHint NOTIFY changed)
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY candidatesChanged)
    Q_PROPERTY(int selected READ selected NOTIFY changed)
    Q_PROPERTY(QString pageIndicator READ pageIndicator NOTIFY changed)
    Q_PROPERTY(QString actionToken READ actionToken NOTIFY changed)
    Q_PROPERTY(bool previousPageAvailable READ previousPageAvailable NOTIFY changed)
    Q_PROPERTY(bool nextPageAvailable READ nextPageAvailable NOTIFY changed)
    Q_PROPERTY(bool voiceActive READ voiceActive NOTIFY changed)
    Q_PROPERTY(bool listening READ listening NOTIFY changed)
    Q_PROPERTY(bool reviewing READ reviewing NOTIFY changed)
    Q_PROPERTY(qreal voiceLevel READ voiceLevel NOTIFY voiceLevelChanged)
    Q_PROPERTY(int windowWidth READ windowWidth NOTIFY changed)
    Q_PROPERTY(int windowHeight READ windowHeight NOTIFY changed)
    Q_PROPERTY(int windowHeightLimit READ windowHeightLimit NOTIFY changed)
    Q_PROPERTY(int candidateHeight READ candidateHeight NOTIFY changed)
    Q_PROPERTY(bool vertical READ vertical NOTIFY changed)
    Q_PROPERTY(QString theme READ theme NOTIFY changed)
    Q_PROPERTY(QString animationStyle READ animationStyle NOTIFY changed)
    Q_PROPERTY(int fontSize READ fontSize NOTIFY changed)
    Q_PROPERTY(int cornerRadius READ cornerRadius NOTIFY changed)
    Q_PROPERTY(int backgroundOpacity READ backgroundOpacity NOTIFY changed)
    Q_PROPERTY(int windowX READ windowX NOTIFY changed)
    Q_PROPERTY(int windowY READ windowY NOTIFY changed)
public:
    explicit CandidateController(QObject *parent = nullptr);
    bool visible() const;
    QString preedit() const;
    QString displayPreedit() const;
    bool editingPreedit() const;
    QString mode() const;
    QString digitHint() const;
    QVariantList candidates() const;
    int selected() const;
    QString pageIndicator() const;
    int windowWidth() const;
    int windowHeight() const;
    int candidateHeight() const;
    bool vertical() const;
    QString theme() const;
    QString animationStyle() const;
    int fontSize() const;
    int cornerRadius() const;
    int backgroundOpacity() const;
    int windowX() const;
    int windowY() const;
    int windowHeightLimit() const;
    QPoint placeWindow(const QSize &size);
    QString actionToken() const;
    bool previousPageAvailable() const;
    bool nextPageAvailable() const;
    bool voiceActive() const;
    bool listening() const;
    bool reviewing() const;
    qreal voiceLevel() const;
    Q_INVOKABLE void selectCandidate(int index, const QString &token);
    Q_INVOKABLE void forgetCandidate(int index, const QString &token);
    Q_INVOKABLE void changePage(bool forward, const QString &token);
public slots:
    void ReloadLanguage();
    void ShowSnapshot(const QString &serialized);
    void Hide();
    void HideSession(const QString &sessionId);
    void ShowVoiceEvent(const QString &serialized);
    void ShowVoicePage(const QString &sessionId, uint page);
    void ApplyConfig(qulonglong version, const QString &serialized);
    QString Status() const;
signals:
    void changed();
    void languageChanged();
    void candidatesChanged();
    void voiceLevelChanged();
private:
    struct LogicalCursor {
        std::optional<QPoint> position;
        int height = 0;
        qreal scale = 1.0;
        QScreen *screen = nullptr;
    };
    LogicalCursor logicalCursor() const;
    int preferredWindowWidth() const;
    QRect workArea() const;
    void loadAppearance();
    void sendCandidateAction(CandidateAction action, int index, const QString &token) const;
    PanelText panel_text_;
    CandidateSnapshot snapshot_;
    QString snapshot_sender_;
    ConfigSnapshot appearance_;
    VoiceEvent voice_;
    uint voice_review_page_ = 1;
    QString hidden_voice_session_;
    QTimer error_timer_;
    bool visible_ = false;
    QPoint window_position_;
    QSize window_size_;
};
}
