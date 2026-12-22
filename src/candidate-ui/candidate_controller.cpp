#include "candidate-ui/candidate_controller.h"
#include "candidate-ui/candidate_geometry.h"
#include "contracts/xdg.h"
#include <QFile>
#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>

#include <algorithm>
#include <cmath>

namespace modernime {
namespace {
constexpr int kMascotTopInset = 66;
constexpr int kMascotReservedWidth = 120;
constexpr int MAX_WINDOW_HEIGHT = 420;

bool hasMascot(CandidateTheme theme) {
    switch (theme) {
    case CandidateTheme::Starlight:
    case CandidateTheme::MoonRabbit:
    case CandidateTheme::MintCat:
    case CandidateTheme::BerryBear:
        return true;
    default:
        return false;
    }
}
} // namespace

CandidateController::CandidateController(QObject *parent) : QObject(parent) {
    auto bus = QDBusConnection::sessionBus();
    bus.connect(QStringLiteral("org.modernime.Service1"), QStringLiteral("/org/modernime/Service1"),
                QStringLiteral("org.modernime.Service1"), QStringLiteral("ConfigChanged"), this,
                SLOT(ApplyConfig(qulonglong,QString)));
    auto *watcher = new QDBusServiceWatcher(QStringLiteral("org.modernime.Service1"), bus,
                                           QDBusServiceWatcher::WatchForUnregistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (voiceActive()) HideSession(QString::fromStdString(voice_.session_id));
    });
    loadAppearance();
    error_timer_.setSingleShot(true);
    error_timer_.setInterval(6'000);
    connect(&error_timer_, &QTimer::timeout, this, [this] {
        if (voice_.state != VoiceState::Error) return;
        voice_ = {};
        visible_ = snapshot_.visible;
        emit candidatesChanged();
        emit changed();
    });
}
bool CandidateController::visible() const { return visible_; }
QString CandidateController::preedit() const { return voice_.state == VoiceState::Idle ? QString::fromUtf8(snapshot_.preedit) : QString{}; }
QString CandidateController::displayPreedit() const {
    if (voice_.state != VoiceState::Idle) return {};
    const auto &source = snapshot_.display_preedit.empty() ? snapshot_.preedit : snapshot_.display_preedit;
    if (snapshot_.preedit_cursor >= 0 && static_cast<size_t>(snapshot_.preedit_cursor) < snapshot_.preedit.size()) {
        std::string withCursor = snapshot_.preedit;
        withCursor.insert(static_cast<size_t>(snapshot_.preedit_cursor), "▏");
        return QString::fromUtf8(withCursor);
    }
    return QString::fromUtf8(source);
}
QString CandidateController::mode() const {
    switch (voice_.state) {
    case VoiceState::Starting: return QStringLiteral("↻ 正在连接麦克风");
    case VoiceState::Listening: return QStringLiteral("聆听中");
    case VoiceState::Finalizing: return QStringLiteral("正在整理");
    case VoiceState::Review: return QStringLiteral("识别完成");
    case VoiceState::Error: return QStringLiteral("! 语音错误");
    default: return QString::fromStdString(snapshot_.mode);
    }
}

QString CandidateController::digitHint() const {
    return voiceActive() ? QString{} : QString::fromStdString(snapshot_.digit_hint);
}

QVariantList CandidateController::candidates() const {
    QVariantList result;
    const bool showingVoice = voice_.state == VoiceState::Starting || voice_.state == VoiceState::Listening || voice_.state == VoiceState::Finalizing || voice_.state == VoiceState::Review || voice_.state == VoiceState::Error;
    std::vector<Candidate> voiceItems;
    const auto *items = &snapshot_.candidates;
    if (showingVoice) {
        const auto text = voice_.text.empty() ? (voice_.state == VoiceState::Error ? voiceErrorText().toStdString() :
                                                listening() ? "请说话…" : "…") : voice_.text;
        const auto annotation = voice_.state == VoiceState::Review ? "Enter 提交  Esc 取消" : voice_.state == VoiceState::Error ? voiceErrorHint().toUtf8().toStdString() : "Esc 取消";
        voiceItems.push_back({text, annotation, false, false});
        items = &voiceItems;
    }
    int index = 0;
    for (const auto &candidate : *items) {
        const bool showTag = showingVoice || candidate.literal || candidate.pinned ||
                             (!candidate.annotation.empty() && candidate.annotation != "拼音" &&
                              candidate.annotation != "个人词库" && candidate.annotation != "表情");
        const auto text = QString::fromStdString(candidate.text);
        const bool pictograph = candidate.annotation == "表情" ||
                                (text.size() >= 2 && text.front().isHighSurrogate() && text.at(1).isLowSurrogate() &&
                                 QChar::surrogateToUcs4(text.front(), text.at(1)) >= 0x1F000 &&
                                 QChar::surrogateToUcs4(text.front(), text.at(1)) <= 0x1FAFF);
        result.push_back(QVariantMap{
            {QStringLiteral("number"), index++ + 1},
            {QStringLiteral("text"), text},
            {QStringLiteral("emoji"), pictograph},
            {QStringLiteral("annotation"), showTag ? QString::fromUtf8(candidate.annotation) : QString{}},
            {QStringLiteral("pinned"), candidate.pinned},
        });
    }
    return result;
}
int CandidateController::selected() const { return snapshot_.selected; }
QString CandidateController::pageIndicator() const {
    return !voiceActive() && snapshot_.pages > 1 ? QStringLiteral("%1/%2").arg(snapshot_.page).arg(snapshot_.pages) : QString{};
}
QString CandidateController::actionToken() const {
    if (!snapshot_.visible || voiceActive() || !snapshot_.action_revision || snapshot_sender_.isEmpty()) return {};
    return QStringLiteral("%1:%2").arg(QString::fromUtf8(snapshot_.producer_id)).arg(snapshot_.action_revision);
}
bool CandidateController::previousPageAvailable() const { return !actionToken().isEmpty() && snapshot_.page > 1; }
bool CandidateController::nextPageAvailable() const { return !actionToken().isEmpty() && snapshot_.page < snapshot_.pages; }
bool CandidateController::voiceActive() const { return voice_.state != VoiceState::Idle; }
bool CandidateController::listening() const { return voice_.state == VoiceState::Listening; }
qreal CandidateController::voiceLevel() const {
    if (!listening() || !std::isfinite(voice_.level) || voice_.level <= 0) return 0;
    return std::clamp(std::sqrt(static_cast<qreal>(voice_.level)) * 2.5, 0.0, 1.0);
}

void CandidateController::selectCandidate(int index, const QString &token) {
    if (index < 0 || static_cast<size_t>(index) >= snapshot_.candidates.size()) return;
    sendCandidateAction(CandidateAction::Select, index, token);
}

void CandidateController::forgetCandidate(int index, const QString &token) {
    if (index < 0 || static_cast<size_t>(index) >= snapshot_.candidates.size()) return;
    sendCandidateAction(CandidateAction::Forget, index, token);
}

void CandidateController::changePage(bool forward, const QString &token) {
    if (forward ? !nextPageAvailable() : !previousPageAvailable()) return;
    sendCandidateAction(forward ? CandidateAction::NextPage : CandidateAction::PreviousPage, 0, token);
}

int CandidateController::windowHeight() const {
    return candidateHeight() + (hasMascot(appearance_.theme) ? kMascotTopInset : 0);
}
int CandidateController::windowHeightLimit() const {
    const auto area = workArea();
    return area.isEmpty() ? MAX_WINDOW_HEIGHT : std::min(MAX_WINDOW_HEIGHT, area.height());
}
int CandidateController::candidateHeight() const { return std::max(52, appearance_.font_size + 36); }
int CandidateController::windowWidth() const {
    const auto area = workArea();
    const int preferredWidth = preferredWindowWidth();
    return area.isEmpty() ? preferredWidth : std::min(preferredWidth, area.width());
}
int CandidateController::preferredWindowWidth() const {
    if (voiceActive()) return hasMascot(appearance_.theme) ? 560 : 440;
    if (vertical()) return std::max(420, appearance_.font_size * 19);
    const auto textWidth = [](const QString &text, int pixelSize, bool bold = false) {
        QFont font;
        font.setPixelSize(pixelSize);
        font.setBold(bold);
        return QFontMetrics(font).horizontalAdvance(text);
    };
    const int preeditSize = std::max(12, appearance_.font_size - 1);
    const int indexSize = std::max(11, appearance_.font_size - 2);
    const int candidateSize = appearance_.font_size + 1;
    const int annotationSize = std::max(11, appearance_.font_size - 3);
    int headerWidth = textWidth(mode(), preeditSize, true) + 12 + std::min(240, textWidth(displayPreedit(), preeditSize)) + 16;
    if (!snapshot_.digit_hint.empty()) {
        headerWidth += 8 + textWidth(digitHint(), std::min(preeditSize, 17));
    }
    const auto page = pageIndicator();
    if (!page.isEmpty()) headerWidth += textWidth(page, annotationSize) + 72;
    int candidatesWidth = 0;
    for (const auto &candidate : candidates()) {
        const auto item = candidate.toMap();
        int candidateWidth = 16 + textWidth(item.value(QStringLiteral("text")).toString(), candidateSize);
        const auto annotation = item.value(QStringLiteral("annotation")).toString();
        if (voiceActive()) {
            candidateWidth = std::max(candidateWidth, textWidth(annotation, annotationSize));
        } else {
            candidateWidth += 14 + std::max(18, textWidth(item.value(QStringLiteral("number")).toString(), indexSize) + 8);
            if (!annotation.isEmpty()) candidateWidth += 18 + textWidth(annotation, annotationSize);
        }
        candidatesWidth += candidateWidth + 6;
    }
    const int mascotWidth = hasMascot(appearance_.theme) ? kMascotReservedWidth : 0;
    return std::clamp(std::max(headerWidth, candidatesWidth) + 32 + mascotWidth, 240, 1'280);
}
bool CandidateController::vertical() const { return snapshot_.layout == CandidateLayout::Vertical; }
QString CandidateController::theme() const {
    switch (appearance_.theme) {
    case CandidateTheme::Aurora: return QStringLiteral("aurora");
    case CandidateTheme::Cloud: return QStringLiteral("cloud");
    case CandidateTheme::Ink: return QStringLiteral("ink");
    case CandidateTheme::Starlight: return QStringLiteral("starlight");
    case CandidateTheme::Sakura: return QStringLiteral("sakura");
    case CandidateTheme::Matcha: return QStringLiteral("matcha");
    case CandidateTheme::Lavender: return QStringLiteral("lavender");
    case CandidateTheme::PeachSoda: return QStringLiteral("peach-soda");
    case CandidateTheme::MoonRabbit: return QStringLiteral("moon-rabbit");
    case CandidateTheme::MintCat: return QStringLiteral("mint-cat");
    case CandidateTheme::BerryBear: return QStringLiteral("berry-bear");
    case CandidateTheme::CyberNeon: return QStringLiteral("cyber-neon");
    case CandidateTheme::SunsetGlow: return QStringLiteral("sunset-glow");
    case CandidateTheme::ObsidianGold: return QStringLiteral("obsidian-gold");
    case CandidateTheme::CrystalSky: return QStringLiteral("crystal-sky");
    default: return QStringLiteral("midnight");
    }
}
QString CandidateController::animationStyle() const {
    switch (appearance_.animation_style) {
    case AnimationStyle::Soft: return QStringLiteral("soft");
    case AnimationStyle::Off: return QStringLiteral("off");
    default: return QStringLiteral("pop");
    }
}
int CandidateController::fontSize() const { return appearance_.font_size; }
int CandidateController::cornerRadius() const { return appearance_.corner_radius; }
int CandidateController::backgroundOpacity() const { return appearance_.opacity; }
int CandidateController::windowX() const { return window_position_.x(); }
int CandidateController::windowY() const { return window_position_.y(); }

QPoint CandidateController::placeWindow(const QSize &size) {
    const auto cursor = logicalCursor();
    if (!cursor.screen || size.isEmpty()) return window_position_;

    const auto area = candidateWorkArea(cursor.screen->availableGeometry());
    const int topInset = hasMascot(appearance_.theme) ? std::min(kMascotTopInset, size.height() - 1) : 0;
    window_position_ = candidateWindowPosition(area, size, cursor.position, cursor.height, topInset);
    window_size_ = size;
    return window_position_;
}

void CandidateController::loadAppearance() {
    const auto path = xdgPaths().config / "config.json";
    if (userFileState(path) != UserFileState::Regular) return;
    QFile file(QString::fromStdString(path.string()));
    if (!file.open(QIODevice::ReadOnly) || file.size() > static_cast<qint64>(kMaxConfigBytes)) return;
    if (const auto config = parseConfigSnapshot(file.readAll().toStdString())) appearance_ = *config;
}

void CandidateController::ApplyConfig(qulonglong, const QString &serialized) {
    const auto config = parseConfigSnapshot(serialized.toUtf8().toStdString());
    if (!config) return;
    appearance_ = *config;
    emit changed();
}
QString CandidateController::voiceErrorText() const {
    switch (voice_.error.value_or(ErrorCode::InvalidRequest)) {
    case ErrorCode::AudioDeviceMissing: return QStringLiteral("未找到可用麦克风");
    case ErrorCode::AudioPermissionDenied: return QStringLiteral("麦克风权限被拒绝");
    case ErrorCode::AudioBufferOverrun: return QStringLiteral("录音缓冲区溢出");
    case ErrorCode::AudioStreamSilent: return QStringLiteral("麦克风连接无音频");
    case ErrorCode::ModelMissing: return QStringLiteral("语音模型未安装");
    case ErrorCode::ModelCorrupt: return QStringLiteral("语音模型已损坏");
    case ErrorCode::ModelLoadFailed: return QStringLiteral("语音模型无法加载");
    case ErrorCode::RecognizerTooSlow: return QStringLiteral("语音识别速度过慢");
    case ErrorCode::FocusChanged: return QStringLiteral("输入焦点已改变");
    case ErrorCode::EmptySpeech: return QStringLiteral("未检测到语音");
    case ErrorCode::RecognizerNoResult: return QStringLiteral("听到了语音，但未识别出文字");
    case ErrorCode::StorageFailure: return QStringLiteral("语音配置无法保存");
    default: return QStringLiteral("语音请求未完成");
    }
}
QString CandidateController::voiceErrorHint() const {
    switch (voice_.error.value_or(ErrorCode::InvalidRequest)) {
    case ErrorCode::AudioDeviceMissing: return QStringLiteral("检查麦克风；蓝牙需切到 HFP/HSP");
    case ErrorCode::AudioStreamSilent: return QStringLiteral("蓝牙连接假在线；重连耳机或改用内置麦克风");
    case ErrorCode::EmptySpeech: return QStringLiteral("靠近麦克风说话，或检查输入音量");
    case ErrorCode::ModelMissing:
    case ErrorCode::ModelCorrupt:
    case ErrorCode::ModelLoadFailed: return QStringLiteral("在设置的「语音」页重新下载并校验模型");
    case ErrorCode::RecognizerNoResult: return QStringLiteral("短词或专名可加入个人词库后重试");
    default: return QStringLiteral("Esc 关闭");
    }
}
CandidateController::LogicalCursor CandidateController::logicalCursor() const {
    LogicalCursor result;
    result.screen = QGuiApplication::primaryScreen();
    const QPoint nativePoint(snapshot_.cursor_x, snapshot_.cursor_y);
    if (nativePoint == QPoint(-1, -1) && snapshot_.cursor_height <= 0) return result;
    result.position = nativePoint;
    result.height = snapshot_.cursor_height;

    // Fcitx's Qt X11 frontend deliberately converts Qt's device-independent
    // cursor rectangle to native pixels before publishing it. QWindow::setX/Y
    // expects device-independent coordinates and converts them back to native
    // pixels. Feeding the Fcitx values through unchanged therefore applies the
    // desktop scale twice (for example 300 becomes 450 at 150%).
    //
    // Match the inverse of fcitx5-qt's conversion. Screen origins remain in
    // the virtual desktop coordinate space while each screen's size and local
    // cursor offset are scaled by its devicePixelRatio.
    for (auto *screen : QGuiApplication::screens()) {
        const auto geometry = screen->geometry();
        const qreal scale = std::max<qreal>(1.0, screen->devicePixelRatio());
        if (nativeScreenGeometry(geometry, scale).contains(nativePoint)) {
            result.screen = screen;
            break;
        }
    }
    if (!result.screen) return result;
    result.scale = std::max<qreal>(1.0, result.screen->devicePixelRatio());
    const auto origin = result.screen->geometry().topLeft();
    result.position = logicalCursorPosition(nativePoint, origin, result.scale);
    result.height = qRound(snapshot_.cursor_height / result.scale);
    return result;
}

QRect CandidateController::workArea() const {
    const auto *screen = logicalCursor().screen;
    return screen ? candidateWorkArea(screen->availableGeometry()) : QRect{};
}
void CandidateController::ShowSnapshot(const QString &serialized) {
    const auto value = parseCandidateSnapshot(serialized.toUtf8().toStdString());
    if (!value) return;
    const bool sameProducer = value->producer_id == snapshot_.producer_id;
    if (sameProducer && value->sequence < snapshot_.sequence) return;
    const bool updateCandidates = snapshot_.candidates != value->candidates || (value->visible && voiceActive());
    snapshot_ = *value;
    snapshot_sender_ = calledFromDBus() ? message().service() : QString{};
    if (snapshot_.visible) {
        voice_ = {};
        error_timer_.stop();
    }
    visible_ = snapshot_.visible || voice_.state != VoiceState::Idle;
    if (updateCandidates) emit candidatesChanged();
    emit changed();
}
void CandidateController::Hide() { snapshot_.visible = false; if (voice_.state == VoiceState::Idle) visible_ = false; emit changed(); }
void CandidateController::HideSession(const QString &sessionId) {
    hidden_voice_session_ = sessionId;
    if (QString::fromUtf8(voice_.session_id) != sessionId) return;
    voice_ = {};
    error_timer_.stop();
    visible_ = snapshot_.visible;
    emit candidatesChanged();
    emit changed();
}
void CandidateController::ShowVoiceEvent(const QString &serialized) {
    const auto value = parseVoiceEvent(serialized.toUtf8().toStdString());
    if (!value) return;
    if (QString::fromUtf8(value->session_id) == hidden_voice_session_) return;
    const bool changedVisually = voice_.state != value->state || voice_.text != value->text || voice_.error != value->error;
    const bool wasVisible = visible_;
    const auto level = voiceLevel();
    voice_ = *value;
    if (voiceLevel() != level) emit voiceLevelChanged();
    if (voice_.state == VoiceState::Error) error_timer_.start(); else error_timer_.stop();
    visible_ = snapshot_.visible || voice_.state != VoiceState::Idle;
    if (changedVisually) emit candidatesChanged();
    if (changedVisually || wasVisible != visible_) emit changed();
}
QString CandidateController::Status() const {
    QJsonObject value;
    value.insert(QStringLiteral("visible"), visible_);
    if (qEnvironmentVariableIntValue("MODERN_IME_TEST_UI_STATUS") == 1) {
        value.insert(QStringLiteral("preedit"), preedit());
        value.insert(QStringLiteral("digit_hint"), digitHint());
        QJsonObject keys;
        if (visible_ && !voiceActive() && digitHint().isEmpty()) {
            int index = 1;
            for (const auto &candidate : snapshot_.candidates) {
                keys.insert(QString::fromStdString(candidate.text), index++);
            }
        }
        value.insert(QStringLiteral("candidate_keys"), keys);
    }
    value.insert(QStringLiteral("candidate_count"), candidates().size());
    value.insert(QStringLiteral("selected"), selected());
    value.insert(QStringLiteral("page"), snapshot_.page);
    value.insert(QStringLiteral("pages"), snapshot_.pages);
    value.insert(QStringLiteral("theme"), theme());
    value.insert(QStringLiteral("font_size"), fontSize());
    value.insert(QStringLiteral("corner_radius"), cornerRadius());
    value.insert(QStringLiteral("background_opacity"), backgroundOpacity());
    value.insert(QStringLiteral("window_width"), window_size_.isValid() ? window_size_.width() : windowWidth());
    value.insert(QStringLiteral("window_height"), window_size_.isValid() ? window_size_.height() : windowHeight());
    value.insert(QStringLiteral("candidate_height"), candidateHeight());
    value.insert(QStringLiteral("voice_state"), QString::fromStdString(voiceStateName(voice_.state)));
    if (voice_.error) value.insert(QStringLiteral("voice_error"), QString::fromStdString(errorCodeName(*voice_.error)));
    value.insert(QStringLiteral("x"), windowX());
    value.insert(QStringLiteral("y"), windowY());
    const auto cursor = logicalCursor();
    const auto logicalPosition = cursor.position.value_or(QPoint(-1, -1));
    value.insert(QStringLiteral("cursor_native_x"), snapshot_.cursor_x);
    value.insert(QStringLiteral("cursor_native_y"), snapshot_.cursor_y);
    value.insert(QStringLiteral("cursor_logical_x"), logicalPosition.x());
    value.insert(QStringLiteral("cursor_logical_y"), logicalPosition.y());
    value.insert(QStringLiteral("device_pixel_ratio"), cursor.scale);
    return QJsonDocument(value).toJson(QJsonDocument::Compact);
}
void CandidateController::sendCandidateAction(CandidateAction action, int index, const QString &token) const {
    if (token.isEmpty() || token != actionToken()) return;
    auto request = QDBusMessage::createTargetedSignal(snapshot_sender_, QString::fromLatin1(CANDIDATE_UI_PATH),
                                                      QString::fromLatin1(CANDIDATE_UI_SERVICE),
                                                      QString::fromLatin1(CANDIDATE_ACTION_SIGNAL));
    request << QString::fromUtf8(snapshot_.producer_id) << static_cast<qulonglong>(snapshot_.action_revision)
            << static_cast<int>(action) << index;
    QDBusConnection::sessionBus().send(request);
}
}
