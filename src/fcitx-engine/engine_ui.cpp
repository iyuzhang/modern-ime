#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#ifdef emit
#undef emit
#endif
#ifdef foreach
#undef foreach
#endif
#ifdef Q_FOREACH
#undef Q_FOREACH
#endif

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>

#include <algorithm>
#include <cstdlib>

namespace modernime {
namespace {

bool isWaylandFrontend(const fcitx::InputContext *context) {
    if (!context) return false;
    const auto frontend = context->frontendName();
    if (frontend.find("wayland") != std::string::npos) return true;
    const char *sessionType = std::getenv("XDG_SESSION_TYPE");
    const char *display = std::getenv("DISPLAY");
    return sessionType && std::string_view(sessionType) == "wayland" && (!display || *display == '\0');
}

const char *shuangpinShortLabel(PinyinScheme scheme) {
    switch (scheme) {
    case PinyinScheme::ShuangpinXiaohe: return "小鹤";
    case PinyinScheme::ShuangpinZiranma: return "自然码";
    case PinyinScheme::ShuangpinMS: return "微软";
    case PinyinScheme::ShuangpinZiguang: return "紫光";
    case PinyinScheme::ShuangpinABC: return "ABC";
    case PinyinScheme::ShuangpinZhongwenzhixing: return "中星";
    case PinyinScheme::ShuangpinPinyinJiajia: return "加加";
    default: return "";
    }
}

} // namespace

bool ModernEngine::shouldUseModernUi(fcitx::InputContext *context) const {
    if (config_.candidate_ui_mode == CandidateUiMode::Modern) return true;
    if (config_.candidate_ui_mode == CandidateUiMode::Native) return false;
    // Automatically yield to Fcitx5 native InputPanel on Wayland frontends so
    // the compositor places the candidate popup accurately at the caret.
    return !isWaylandFrontend(context);
}

void ModernEngine::installInputPanelCallback(fcitx::InputContext *context) {
    if (!shouldUseModernUi(context)) {
        context->inputPanel().setCustomInputPanelCallback({});
        return;
    }
    context->inputPanel().setCustomInputPanelCallback([this](fcitx::InputContext *input) {
        publish(input, state(input)->hasVisibleCandidates());
    });
}

std::string ModernEngine::modeBadge(const CompositionState *current) const {
    const auto mode = effectiveInputMode(current);
    std::string label = mode == InputMode::Auto ? "智能"
                      : mode == InputMode::English ? "英文"
                      : current->manual_chinese ? "临时中文"
                                                : "中文";
    if (current && current->prediction_active && !current->hasComposition()) {
        return "联想";
    }
    if (mode != InputMode::English) {
        if (const char *sp = shuangpinShortLabel(config_.pinyin_scheme); *sp != '\0') {
            label += "·";
            label += sp;
        }
        if (effectiveTraditional(current)) label += "·繁";
        if (current && current->single_char_only) label += "·单字";
        if (effectivePunctuationMode(current) == PunctuationMode::English) label += "·英标";
    }
    return label;
}

void ModernEngine::publish(fcitx::InputContext *context, bool visible) {
    if (!shouldUseModernUi(context)) {
        if (candidate_snapshot_ && candidate_snapshot_->visible) {
            CandidateSnapshot hidden;
            hidden.producer_id = producer_id_;
            hidden.sequence = ++next_sequence_;
            hidden.visible = false;
            candidate_snapshot_ = std::move(hidden);
            sendCandidateSnapshot();
        }
        return;
    }

    auto *current = state(context);
    CandidateSnapshot snapshot;
    snapshot.producer_id = producer_id_;
    snapshot.sequence = ++next_sequence_;
    snapshot.preedit = current->selected_text + current->buffer;

    const auto &displayBuf = (config_.show_segmented_preedit && current->buffer_cursor >= current->buffer.size() &&
                              !current->segmented_preedit.empty())
                                 ? current->segmented_preedit
                                 : current->buffer;
    snapshot.display_preedit = current->selected_text + displayBuf;
    snapshot.preedit_cursor = (current->buffer_cursor < current->buffer.size())
                                  ? static_cast<int>(current->selected_text.size() + current->buffer_cursor)
                                  : -1;
    snapshot.mode = modeBadge(current);
    snapshot.layout = current->candidate_layout;
    snapshot.visible = visible;

    const auto list = context->inputPanel().candidateList();
    if (list) {
        snapshot.selected = std::max(0, list->cursorIndex());
        if (const auto *pageable = list->toPageable()) {
            snapshot.page = pageable->currentPage() + 1;
            snapshot.pages = std::max(1, pageable->totalPages());
        }
        for (int index = 0; index < list->size(); ++index) {
            const auto global = static_cast<size_t>(std::max(0, snapshot.page - 1)) *
                                    static_cast<size_t>(current->candidate_page_size) +
                                static_cast<size_t>(index);
            const auto annotation = global < current->candidates.size() ? current->candidates[global].annotation : std::string{};
            const auto *modern = dynamic_cast<const ModernCandidate *>(&list->candidate(index));
            snapshot.candidates.push_back({list->candidate(index).text().toString(),
                                           annotation,
                                           modern && modern->candidate().pinned,
                                           modern && modern->candidate().literal});
        }
    }

    const auto rect = context->cursorRect();
    snapshot.cursor_x = rect.left();
    snapshot.cursor_y = rect.top();
    snapshot.cursor_height = rect.height();
    trackCandidatePage(context, list, snapshot);
    candidate_snapshot_ = std::move(snapshot);

    if (candidate_ui_owner_.empty()) {
        if (visible) ensureCandidateUi();
        return;
    }
    if (candidate_ui_publish_ && candidate_ui_publish_->isEnabled()) return;
    candidate_ui_publish_ = instance_->eventLoop().addDeferEvent([this](fcitx::EventSource *) {
        sendCandidateSnapshot();
        return true;
    });
    candidate_ui_publish_->setOneShot();
}

void ModernEngine::trackCandidatePage(fcitx::InputContext *context,
                                      const std::shared_ptr<fcitx::CandidateList> &list,
                                      CandidateSnapshot &snapshot) {
    if (!snapshot.visible || snapshot.candidates.empty()) {
        candidate_context_.unwatch();
        candidate_list_.reset();
        return;
    }
    if (candidate_snapshot_ && candidate_context_.get() == context && candidate_list_.lock() == list &&
        candidate_snapshot_->page == snapshot.page) {
        snapshot.action_revision = candidate_snapshot_->action_revision;
        return;
    }
    candidate_context_ = context->watch();
    candidate_list_ = list;
    snapshot.action_revision = snapshot.sequence;
}

void ModernEngine::handleCandidateAction(fcitx::dbus::Message &message) {
    if (candidate_ui_owner_.empty() || message.sender() != candidate_ui_owner_ || !candidate_snapshot_ ||
        !candidate_snapshot_->action_revision) {
        return;
    }

    std::string producer;
    uint64_t revision = 0;
    int32_t action = 0;
    int32_t index = 0;
    if (!(message >> producer >> revision >> action >> index) ||
        producer != producer_id_ || revision != candidate_snapshot_->action_revision) {
        return;
    }

    auto *context = candidate_context_.get();
    if (!context || !context->hasFocus() || instance_->lastFocusedInputContext() != context ||
        instance_->inputMethod(context) != "modernime") {
        return;
    }
    auto *current = state(context);
    const auto list = candidate_list_.lock();
    if (!list || list != context->inputPanel().candidateList() || !current->hasVisibleCandidates() ||
        !current->voice_session_id.empty() || effectiveInputMode(current) == InputMode::English) {
        return;
    }

    auto *page = list->toPageable();
    if (!page || page->currentPage() + 1 != candidate_snapshot_->page) return;
    switch (static_cast<CandidateAction>(action)) {
    case CandidateAction::Select:
        if (index >= 0 && index < list->size()) list->candidate(index).select(context);
        return;
    case CandidateAction::PreviousPage:
        if (!page->hasPrev()) return;
        page->prev();
        break;
    case CandidateAction::NextPage:
        if (!page->hasNext()) return;
        page->next();
        break;
    case CandidateAction::Forget:
        forgetCandidateAt(context, list, index);
        return;
    default:
        return;
    }
    publish(context, true);
}

void ModernEngine::sendCandidateSnapshot() {
    if (candidate_ui_owner_.empty() || !candidate_snapshot_) return;
    auto message = bus_.createMethodCall(candidate_ui_owner_.c_str(), CANDIDATE_UI_PATH, CANDIDATE_UI_SERVICE, "ShowSnapshot");
    (message << serialize(*candidate_snapshot_)).send();
}

void ModernEngine::ensureCandidateUi() {
    const auto now = std::chrono::steady_clock::now();
    if (last_candidate_ui_start_.time_since_epoch().count() != 0 && now - last_candidate_ui_start_ < std::chrono::seconds(2)) {
        return;
    }
    last_candidate_ui_start_ = now;
    auto command = QStandardPaths::findExecutable(QStringLiteral("modern-ime-candidate-ui"));
    if (command.isEmpty()) {
        const auto userInstall = QDir::homePath() + QStringLiteral("/.local/bin/modern-ime-candidate-ui");
        if (QFileInfo(userInstall).isExecutable()) command = userInstall;
    }
    QProcess::startDetached(command.isEmpty() ? QStringLiteral("modern-ime-candidate-ui") : command);
}

} // namespace modernime
