#include "contracts/contracts.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>

#include <iostream>
#include <optional>
#include <utility>
#include <vector>

namespace {
class VoiceFixture final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.modernime.Service1")

public:
    VoiceFixture(QObject &firstInput, QObject &secondInput) : first_input_(firstInput), second_input_(secondInput) {}

public slots:
    QString GetConfig() const { return QString::fromUtf8(modernime::serialize(modernime::ConfigSnapshot{})); }

    bool StartVoice(const QString &session, qulonglong generation) {
        setDelayedReply(true);
        starts_.push_back({session, message(), generation});
        return false;
    }

    bool StartVoiceForInputPanel(const QString &session, qulonglong generation) {
        ++native_starts_;
        StartVoice(session, generation);
        starts_.back().native = true;
        return false;
    }

    bool StopVoice(const QString &session) {
        setDelayedReply(true);
        stops_.push_back({session, message(), 0});
        return false;
    }

    bool CancelVoice(const QString &) {
        ++cancel_count_;
        return true;
    }

    bool RecordInputPreference(const QString &, const QString &, bool) const { return true; }
    bool RecordSelection(const QString &, const QString &) const { return true; }

    bool CompleteStart(int request) {
        auto *call = requestAt(starts_, request);
        return call && reply(*call);
    }

    bool AcknowledgeStop(int request) {
        auto *call = requestAt(stops_, request);
        return call && reply(*call);
    }

    bool CompleteStop(int request, const QString &text) {
        auto *call = requestAt(stops_, request);
        if (!call || !reply(*call)) return false;

        for (const auto &start : starts_) {
            if (start.session == call->session) {
                publishResult(start, text);
                return true;
            }
        }
        return false;
    }

    bool PublishResult(int startRequest, const QString &text) {
        const auto *call = requestAt(starts_, startRequest);
        if (!call) return false;
        publishResult(*call, text);
        return true;
    }

    bool RestartService() {
        auto bus = QDBusConnection::sessionBus();
        const auto name = QStringLiteral("org.modernime.Service1");
        return bus.unregisterService(name) && bus.registerService(name);
    }

    QString Status() const {
        const auto *focused = QGuiApplication::focusWindow();
        const QJsonObject status{
            {"activeWindow", focused ? focused->title() : QString{}},
            {"starts", static_cast<int>(starts_.size())},
            {"stops", static_cast<int>(stops_.size())},
            {"cancels", cancel_count_},
            {"nativeStarts", native_starts_},
            {"firstReturns", first_input_.property("returns").toInt()},
            {"firstPages", first_input_.property("pages").toInt()},
            {"firstShortcuts", first_input_.property("shortcuts").toInt()},
            {"firstText", first_input_.property("enteredText").toString()},
            {"secondShortcuts", second_input_.property("shortcuts").toInt()},
            {"secondText", second_input_.property("enteredText").toString()},
        };
        return QString::fromUtf8(QJsonDocument(status).toJson(QJsonDocument::Compact));
    }

signals:
    void VoiceUpdated(const QString &serialized);

private:
    struct PendingCall {
        QString session;
        std::optional<QDBusMessage> request;
        qulonglong generation;
        bool native = false;
    };

    static PendingCall *requestAt(std::vector<PendingCall> &calls, int request) {
        if (request < 1 || static_cast<size_t>(request) > calls.size()) return nullptr;
        return &calls[static_cast<size_t>(request - 1)];
    }

    static bool reply(PendingCall &call) {
        const auto request = std::exchange(call.request, std::nullopt);
        return request && QDBusConnection::sessionBus().send(request->createReply(QVariant(true)));
    }

    void publishResult(const PendingCall &start, const QString &text) {
        modernime::VoiceEvent result;
        result.session_id = start.session.toStdString();
        result.focus_generation = start.generation;
        result.state = modernime::VoiceState::Review;
        result.text = text.toStdString();
        const auto payload = QString::fromUtf8(modernime::serialize(result));
        if (!start.native) {
            const auto panel = QStringLiteral("org.modernime.UI1");
            auto message = QDBusMessage::createMethodCall(panel, QStringLiteral("/org/modernime/UI1"), panel,
                                                           QStringLiteral("ShowVoiceEvent"));
            message << payload;
            QDBusConnection::sessionBus().send(message);
        }
        emit VoiceUpdated(payload);
    }

    QObject &first_input_;
    QObject &second_input_;
    std::vector<PendingCall> starts_;
    std::vector<PendingCall> stops_;
    int cancel_count_ = 0;
    int native_starts_ = 0;
};
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QQmlEngine engine;
    QQuickView firstView(&engine, nullptr);
    QQuickView secondView(&engine, nullptr);
    QQmlComponent editor(&engine);
    editor.setData(R"qml(
        import QtQuick 2.15
        Rectangle {
            id: root
            width: 440
            height: 100
            color: "white"
            property alias enteredText: input.text
            property int returns: 0
            property int pages: 0
            property int shortcuts: 0
            TextInput {
                id: input
                anchors.fill: parent
                anchors.margins: 16
                focus: true
                font.pixelSize: 24
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        root.returns += 1
                        event.accepted = true
                    } else if (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp) {
                        root.pages += 1
                        event.accepted = true
                    } else if (event.key === Qt.Key_Slash && (event.modifiers & Qt.ControlModifier)) {
                        root.shortcuts += 1
                        event.accepted = true
                    }
                }
            }
        }
    )qml", QUrl(QStringLiteral("qrc:/modern-ime-fcitx-voice-smoke.qml")));
    auto *firstInput = editor.create();
    auto *secondInput = editor.create();
    if (!firstInput || !secondInput) {
        delete firstInput;
        delete secondInput;
        std::cerr << qPrintable(editor.errorString());
        return 2;
    }

    firstView.setContent(QUrl(), &editor, firstInput);
    secondView.setContent(QUrl(), &editor, secondInput);
    firstView.setTitle(QStringLiteral("Modern IME voice smoke A"));
    secondView.setTitle(QStringLiteral("Modern IME voice smoke B"));
    firstView.setPosition(40, 80);
    secondView.setPosition(520, 80);

    VoiceFixture fixture(*firstInput, *secondInput);
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.modernime.Service1")) ||
        !bus.registerObject(QStringLiteral("/org/modernime/Service1"), &fixture,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)) {
        std::cerr << "could not register the private voice service\n";
        return 3;
    }

    firstView.show();
    secondView.show();
    return app.exec();
}

#include "fcitx_voice_session_smoke.moc"
