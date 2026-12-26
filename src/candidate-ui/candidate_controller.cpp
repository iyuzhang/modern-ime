#include "candidate-ui/candidate_controller.h"
#include "candidate-ui/candidate_geometry.h"
#include "contracts/hotkeys.h"
#include "contracts/xdg.h"
#include "shared/candidate_items.h"
#include "shared/interface_language.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QFontMetrics>
#include <QGuiApplication>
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
    ReloadLanguage();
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
bool CandidateController::editingPreedit() const {
    return voice_.state == VoiceState::Idle && snapshot_.preedit_cursor >= 0 &&
           static_cast<size_t>(snapshot_.preedit_cursor) < snapshot_.preedit.size();
}

QString CandidateController::displayPreedit() const {
    if (voice_.state != VoiceState::Idle) return {};
    if (editingPreedit()) {
        // The panel elides from the left. Keep the caret and the next few keys in view.
        constexpr qsizetype kVisibleTail = 7;
        const auto cursor = snapshot_.preedit_cursor;
        const auto before = QString::fromUtf8(snapshot_.preedit.data(), cursor);
        const auto after = QString::fromUtf8(snapshot_.preedit.data() + cursor);
        return before + QStringLiteral("▏") +
               (after.size() > kVisibleTail ? after.left(kVisibleTail) + QStringLiteral("…") : after);
    }
    return QString::fromUtf8(snapshot_.display_preedit.empty() ? snapshot_.preedit : snapshot_.display_preedit);
}

QString CandidateController::mode() const {
    const auto status = panel_text_.voiceStatus(voice_.state);
    return QString::fromStdString(status.empty() ? snapshot_.mode : status);
}

QString CandidateController::digitHint() const {
    return voiceActive() ? QString{} : QString::fromStdString(snapshot_.digit_hint);
}

QVariantList CandidateController::candidates() const {
    if (reviewing()) {
        const auto review = voiceReviewPage(voice_.text, voice_review_page_, false);
        const auto hint = panel_text_.voiceControlHint(voice_.state, appearance_, review.page, review.pages);
        return candidateItems({{review.text, hint, false, false}}, true);
    }
    const bool showingVoice = voice_.state == VoiceState::Starting || voice_.state == VoiceState::Listening ||
                              voice_.state == VoiceState::Finalizing || voice_.state == VoiceState::Error;
    std::vector<Candidate> voiceItems;
    const auto *items = &snapshot_.candidates;
    if (showingVoice) {
        const auto error = voice_.error.value_or(ErrorCode::InvalidRequest);
        const auto text = voice_.text.empty() ? (voice_.state == VoiceState::Error ? panel_text_.voiceErrorText(error) :
                                                listening() ? panel_text_.listeningPrompt() : "…") : voice_.text;
        const auto annotation = voice_.state == VoiceState::Error ? panel_text_.voiceErrorHint(error)
                                                                  : panel_text_.voiceControlHint(voice_.state, appearance_);
        voiceItems.push_back({text, annotation, false, false});
        items = &voiceItems;
    }
    return candidateItems(*items, showingVoice);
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
bool CandidateController::reviewing() const { return voice_.state == VoiceState::Review; }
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
    if (voiceActive()) {
        // Leave room for three lines of reviewed text and the actions at large font sizes.
        const int textWidth = std::max(440, 18 * (fontSize() + 1) + 44);
        return textWidth + (hasMascot(appearance_.theme) ? kMascotReservedWidth : 0);
    }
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
        const auto annotation = panel_text_.annotation(item.value(QStringLiteral("annotation")).toString());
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
    if (const auto config = parseConfigSnapshot(file.readAll().toStdString())) {
        appearance_ = *config;
        restoreInvalidHotkeys(appearance_);
    }
}

void CandidateController::ApplyConfig(qulonglong, const QString &serialized) {
    const auto config = parseConfigSnapshot(serialized.toUtf8().toStdString());
    if (!config) return;
    appearance_ = *config;
    restoreInvalidHotkeys(appearance_);
    if (voiceActive()) emit candidatesChanged();
    emit changed();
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
void CandidateController::ReloadLanguage() {
    auto *previous = panel_text_.translator();
    if (!panel_text_.setEnglish(prefersEnglishInterface())) return;
    if (previous) QCoreApplication::removeTranslator(previous);
    if (auto *next = panel_text_.translator()) QCoreApplication::installTranslator(next);
    emit languageChanged();
    emit candidatesChanged();
    emit changed();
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
    const bool changedVisually = voice_.session_id != value->session_id || voice_.state != value->state ||
                                 voice_.text != value->text || voice_.error != value->error;
    if (changedVisually) voice_review_page_ = 1;
    const bool wasVisible = visible_;
    const auto level = voiceLevel();
    voice_ = *value;
    if (voiceLevel() != level) emit voiceLevelChanged();
    if (voice_.state == VoiceState::Error) error_timer_.start(); else error_timer_.stop();
    visible_ = snapshot_.visible || voice_.state != VoiceState::Idle;
    if (changedVisually) emit candidatesChanged();
    if (changedVisually || wasVisible != visible_) emit changed();
}
void CandidateController::ShowVoicePage(const QString &sessionId, uint page) {
    if (!reviewing() || sessionId.isEmpty() || sessionId != QString::fromUtf8(voice_.session_id)) return;
    const auto review = voiceReviewPage(voice_.text, page, false);
    if (voice_review_page_ == review.page) return;
    voice_review_page_ = review.page;
    emit candidatesChanged();
    emit changed();
}
QString CandidateController::Status() const {
    QJsonObject value;
    value.insert(QStringLiteral("visible"), visible_);
    if (qEnvironmentVariableIntValue("MODERN_IME_TEST_UI_STATUS") == 1) {
        if (reviewing()) value.insert(QStringLiteral("voice_review_page"), static_cast<int>(voice_review_page_));
        value.insert(QStringLiteral("preedit"), preedit());
        value.insert(QStringLiteral("display_preedit"), displayPreedit());
        value.insert(QStringLiteral("mode"), mode());
        value.insert(QStringLiteral("tech_label"), QCoreApplication::translate("CandidateLabels", "开发词"));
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
