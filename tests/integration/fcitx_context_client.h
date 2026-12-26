#pragma once

#include "contracts/contracts.h"

#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/textformatflags.h>

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QThread>

#include <stdexcept>
#include <string_view>

namespace modernime::test {
using fcitx::CapabilityFlag;
using fcitx::KeyState;
using StringPair = QPair<QString, QString>;
using TextList = QList<QPair<QString, int>>;
constexpr auto kFcitx = "org.fcitx.Fcitx5";
constexpr auto kContext = "org.fcitx.Fcitx.InputContext1";
constexpr auto kService = "org.modernime.Service1";
constexpr auto kUi = "org.modernime.UI1";

inline void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

inline void await(const auto &condition, const char *failure) {
    QDeadlineTimer timer(3000);
    do {
        QCoreApplication::processEvents();
        if (condition()) return;
        QThread::msleep(10);
    } while (!timer.hasExpired());
    throw std::runtime_error(failure);
}

inline bool registered(const QString &name) {
    return QDBusConnection::sessionBus().interface()->isServiceRegistered(name).value();
}

inline QVariant call(const QString &name, const QString &path, const QString &interface,
                     const QString &method, const QVariantList &args = {}) {
    auto request = QDBusMessage::createMethodCall(name, path, interface, method);
    request.setArguments(args);
    const auto reply = QDBusConnection::sessionBus().call(request, QDBus::Block, 3000);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        throw std::runtime_error((method + ": " + reply.errorMessage()).toStdString());
    }
    return reply.arguments().value(0);
}

inline QVariant service(const QString &method, const QVariantList &args = {}) {
    return call(kService, "/org/modernime/Service1", kService, method, args);
}

inline QJsonObject popup() {
    const auto status = call(kUi, "/org/modernime/UI1", kUi, "Status");
    return QJsonDocument::fromJson(status.toString().toUtf8()).object();
}

inline QString plainText(const QVariant &value) {
    QString result;
    for (const auto &part : qdbus_cast<TextList>(value)) result += part.first;
    return result;
}

class FcitxContextClient final : public QObject {
    Q_OBJECT
public:
    ~FcitxContextClient() override {
        if (ui_.state() != QProcess::NotRunning) {
            ui_.terminate();
            ui_.waitForFinished(2000);
        }
    }

    void run(const QString &candidateUi);

private slots:
    void committed(const QString &text) {
        committedWithPreedit_ |= !clientPreedit_.isEmpty();
        committed_ += text;
        lastCommit_ = text;
    }
    void preeditUpdated(const QDBusMessage &message) {
        const auto text = message.arguments().at(0);
        clientPreedit_ = plainText(text);
        highlighted_.clear();
        focusOutText_.clear();
        for (const auto &part : qdbus_cast<TextList>(text)) {
            if (part.second & static_cast<int>(fcitx::TextFormatFlag::HighLight)) highlighted_ += part.first;
            if (!(part.second & static_cast<int>(fcitx::TextFormatFlag::DontCommit))) focusOutText_ += part.first;
        }
    }
    void panelUpdated(const QDBusMessage &message) {
        const auto args = message.arguments();
        preedit_ = plainText(args.at(0));
        auxUp_ = plainText(args.at(2));
        candidates_ = qdbus_cast<QList<StringPair>>(args.at(4));
        selected_ = args.at(5).toInt();
        layoutHint_ = args.at(6).toInt();
        pageHasPrevious_ = args.at(7).toBool();
    }

private:
    void checkColdStart();
    void checkNativePanel();
    void checkNativeLayout(int horizontal);
    void checkRecovery(const QString &candidateUi);
    void checkPrivateInput();
    void checkLearningReset();
    void checkPinyinCorrections();
    void checkMixedPinyin();
    void checkStructuredInput();
    void highlightPrefix(const QString &text);
    void checkCharacterLearning();
    void checkContinuation();
    void checkPrefixSelection();
    void checkComposition();
    void checkDigitRouting();
    void checkUnboundDigits();
    void checkDigitPolicy();
    void checkCandidateRefresh();
    void checkInlinePreedit();
    void checkDigitSpacing();
    void checkCursorSpacing();
    void checkDelayedCommit();
    void checkQueuedSpacing();
    void checkDelayedNumber();
    void checkPendingQuantity();
    void checkDelayedSeparators();
    void checkConsecutiveCommits();
    void checkInlineCommitEcho();
    void checkResetBeforeEcho();
    void checkDigitReset();
    void checkDigitEdits();
    void checkSmartPairs();
    void checkDirectPairEdits();
    void checkDelayedArguments();
    void checkInterruptedPairs();
    void checkSplitPairUpdates();
    void reportEnd(const QString &text);
    void checkPunctuationToggle();
    void checkMixedPunctuation();
    void checkFocusAndModeChanges();
    void checkAssignments();
    void checkMixedCommands();
    void direct(std::string_view text);
    void checkClientReset();
    void checkBatchedClientEdits();
    void checkSplitAcknowledgements();
    void checkOverlappingDirectKeys();
    void checkDelayedLiteralCommit();
    void checkSplitCaretUpdates();
    void checkLineBoundaries();
    void checkLongClientText();
    void checkOrderedLiterals();
    void checkInlineCode();
    void checkGlobsAndSubscripts();
    void checkPathsAndUrls();
    void checkTerminalPunctuation();
    void checkShuangpin();
    void measureTyping(std::string_view pattern, int repeats);
    void checkLongComposition();
    void checkForgetShortcut();
    void checkPausedLearningAndExit();

    void connectToFcitx(const QString &program = QStringLiteral("modern-ime-context-smoke")) {
        await([] { return registered("org.freedesktop.portal.Fcitx"); }, "Fcitx frontend unavailable");
        qDBusRegisterMetaType<StringPair>();
        qDBusRegisterMetaType<QList<StringPair>>();
        const QList<StringPair> options{{"program", program}};
        path_ = call(kFcitx, "/org/freedesktop/portal/inputmethod", "org.fcitx.Fcitx.InputMethod1",
                     "CreateInputContext", {QVariant::fromValue(options)}).value<QDBusObjectPath>().path();
        auto bus = QDBusConnection::sessionBus();
        require(bus.connect(kFcitx, path_, kContext, "CommitString", this, SLOT(committed(QString))),
                "Could not connect CommitString");
        require(bus.connect(kFcitx, path_, kContext, "UpdateFormattedPreedit", this, SLOT(preeditUpdated(QDBusMessage))),
                "Could not connect UpdateFormattedPreedit");
        require(bus.connect(kFcitx, path_, kContext, "UpdateClientSideUI", this, SLOT(panelUpdated(QDBusMessage))),
                "Could not connect UpdateClientSideUI");
        capabilities();
        context("FocusIn");
        controller("Activate");
        controller("SetCurrentIM", {"modernime"});
        require(controller("CurrentInputMethod") == "modernime", "Could not activate Modern IME");
    }

    void configure() {
        const auto snapshot = modernime::parseConfigSnapshot(service("GetConfig").toString().toStdString());
        require(snapshot.has_value(), "Could not read configuration version");
        config_.version = snapshot->version;
        require(service("UpdateConfig", {QString::fromStdString(modernime::serialize(config_))}).toBool(),
                "Configuration rejected");
        controller("ReloadAddonConfig", {"modernime"});
    }

    void startPopup(const QString &executable) {
        ui_.start(executable);
        require(ui_.waitForStarted(), "Popup failed to start");
        await([] { return registered(kUi); }, "Popup failed to acquire its name");
    }

    void stopPopup() {
        ui_.terminate();
        require(ui_.waitForFinished(2000), "Popup failed to exit");
        await([] { return !registered(kUi); }, "Popup retained its name");
    }

    void capabilities(CapabilityFlag additional = CapabilityFlag::NoFlag, bool surroundingText = true) {
        fcitx::CapabilityFlags flags{CapabilityFlag::ClientSideInputPanel, CapabilityFlag::Preedit,
                                     CapabilityFlag::FormattedPreedit, additional};
        if (surroundingText) flags |= CapabilityFlag::SurroundingText;
        context("SetCapability", {QVariant::fromValue<qulonglong>(flags.toInteger())});
    }

    void type(std::string_view text) {
        for (const auto ch : text) key(static_cast<uint>(ch));
    }

    bool key(uint sym, KeyState state = KeyState::NoState) {
        const auto event = [&](bool release) {
            return context("ProcessKeyEvent", {sym, 0u, static_cast<uint>(state), release, ++time_}).toBool();
        };
        const bool handled = event(false);
        event(true);
        return handled;
    }

    void expectSingleCommit(const QString &text) {
        expectCommit(text);
        require(lastCommit_ == text, "One key produced multiple CommitString events");
    }

    void expectCommit(const QString &text) {
        try {
            await([&] { return committed_ == text; }, "Commit timeout");
        } catch (const std::runtime_error &) {
            throw std::runtime_error(QString("Expected commit [%1], received [%2]").arg(text, committed_).toStdString());
        }
        require(!committedWithPreedit_, "The engine committed before clearing the client preedit");
        committed_.clear();
    }

    QVariant controller(const QString &method, const QVariantList &args = {}) {
        return call(kFcitx, "/controller", "org.fcitx.Fcitx.Controller1", method, args);
    }

    QVariant context(const QString &method, const QVariantList &args = {}) {
        return call(kFcitx, path_, kContext, method, args);
    }

    QString path_;
    modernime::ConfigSnapshot config_;
    QProcess ui_;
    QString committed_;
    QString lastCommit_;
    QString clientPreedit_;
    QString highlighted_;
    QString focusOutText_;
    bool committedWithPreedit_ = false;
    QString preedit_;
    QString auxUp_;
    QList<StringPair> candidates_;
    int selected_ = -1;
    int layoutHint_ = 0;
    bool pageHasPrevious_ = false;
    uint time_ = 1;
};

} // namespace modernime::test
