#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx-utils/utf8.h>

#include <cstdlib>
#include <functional>
#include <string_view>

namespace modernime {
namespace {

class ModernCandidateList final : public fcitx::CommonCandidateList {
public:
    fcitx::CandidateLayoutHint layoutHint() const override;
    void setPage(int page) override;
    std::function<void(ModernCandidateList &)> onPageChanged;
};

bool isWaylandFrontend(const fcitx::InputContext *context) {
    if (context->frontendName().find("wayland") != std::string_view::npos ||
        context->display().starts_with("wayland:")) return true;
    const auto *sessionType = std::getenv("XDG_SESSION_TYPE");
    return sessionType && std::string_view(sessionType) == "wayland";
}

void restorePosition(fcitx::CommonCandidateList &list, const std::shared_ptr<fcitx::CandidateList> &previous) {
    if (!previous || !previous->toPageable()) return;
    const auto page = previous->toPageable()->currentPage();
    if (page < 0 || page >= list.totalPages()) return;
    list.setPage(page);
    const auto index = previous->cursorIndex();
    if (index >= 0 && index < list.size()) list.setGlobalCursorIndex(page * list.pageSize() + index);
}

void setPreedit(fcitx::InputPanel &panel, const CompositionState &current, const ConfigSnapshot &config) {
    const bool editing = current.buffer_cursor < current.buffer.size();
    const auto &buffer = config.show_segmented_preedit && !editing ? current.segmented_preedit : current.buffer;
    const int cursor = static_cast<int>(current.selected_text.size() + (editing ? current.buffer_cursor : buffer.size()));
    const auto append = [&](fcitx::Text &text, const std::string &reading, fcitx::TextFormatFlags format) {
        if (!current.selected_text.empty()) text.append(current.selected_text, format);
        if (current.selecting_prefix) {
            text.append(reading.substr(0, current.buffer_cursor), format | fcitx::TextFormatFlag::HighLight);
            text.append(reading.substr(current.buffer_cursor), format);
        } else if (!reading.empty()) {
            text.append(reading, format);
        }
    };
    fcitx::Text preedit;
    append(preedit, buffer, fcitx::TextFormatFlags{});
    preedit.setCursor(cursor);
    panel.setPreedit(preedit);

    // Keep both parts of the inline preedit visible. By default, ask Fcitx
    // and the frontend to discard it if focus moves before a commit arrives.
    fcitx::TextFormatFlags format{fcitx::TextFormatFlag::Underline};
    if (!config.commit_preedit_on_focus_out) format |= fcitx::TextFormatFlag::DontCommit;
    fcitx::Text client;
    append(client, current.buffer, format);
    client.setCursor(static_cast<int>(current.selected_text.size() + current.buffer_cursor));
    panel.setClientPreedit(client);
}

} // namespace

std::string ModernEngine::digitHint(const CompositionState *current) const {
    if (!current->hasComposition() || current->digit_action == DigitAction::Select) return {};
    return panel_text_.digitHint(current->digit_action == DigitAction::AppendLiteral,
                                 current->candidates.size() > 1, config_);
}

void ModernEngine::renderCandidates(fcitx::InputContext *context, bool preservePosition) {
    const auto *current = state(context);
    auto list = std::make_unique<ModernCandidateList>();
    list->setPageSize(current->candidate_page_size);
    list->setCursorKeepInSamePage(true);
    list->setCursorPositionAfterPaging(fcitx::CursorPositionAfterPaging::ResetToFirst);
    list->setLayoutHint(current->candidate_layout == CandidateLayout::Vertical
                            ? fcitx::CandidateLayoutHint::Vertical
                            : fcitx::CandidateLayoutHint::Horizontal);
    for (size_t i = 0; i < current->candidates.size(); ++i) {
        list->append<ModernCandidate>(this, current->candidates[i], i, panel_text_);
    }
    if (list->size() > 0) list->setGlobalCursorIndex(0);

    auto &panel = context->inputPanel();
    if (preservePosition) restorePosition(*list, panel.candidateList());
    if (current->digit_action != DigitAction::Select) {
        // Fcitx Classic UI pages the list directly on mouse clicks and wheel events.
        list->onPageChanged = [this, input = context->watch()](ModernCandidateList &source) {
            auto *owner = input.get();
            if (!owner || owner->inputPanel().candidateList().get() != &source) return;
            if (state(owner)->digit_action != DigitAction::Select) refreshAfterNavigation(owner);
        };
    }
    installInputPanelCallback(context);
    setPreedit(panel, *current, config_);
    panel.setCandidateList(std::move(list));
    context->updatePreedit();
    refreshInputPanel(context);
}

void ModernEngine::refreshInputPanel(fcitx::InputContext *context) {
    const auto *current = state(context);
    const auto hint = digitHint(current);
    if (auto *list = dynamic_cast<ModernCandidateList *>(context->inputPanel().candidateList().get());
        list && list->size() && list->label(0).empty() && hint.empty()) {
        list->setLabels({"1. ", "2. ", "3. ", "4. ", "5. ", "6. ", "7. ", "8. ", "9. "});
    }
    if (shouldUseModernUi(context)) {
        context->inputPanel().setAuxUp(fcitx::Text{});
    } else {
        auto label = "[" + modeBadge(current) + "] ";
        if (!hint.empty()) label += hint + "  ";
        context->inputPanel().setAuxUp(fcitx::Text(label));
        publish(context, false);
    }
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

bool ModernEngine::wantsModernUi(fcitx::InputContext *context) const {
    if (isPrivateInput(context) || config_.candidate_ui_mode == CandidateUiMode::Native) return false;
    // Keep the Wayland compositor in charge of focus, even with a saved X11 override.
    if (isWaylandFrontend(context)) return false;
    if (config_.candidate_ui_mode == CandidateUiMode::Modern) return true;
    // Treat an ungrouped X11 D-Bus client's panel flag as a capability, not an explicit request.
    return context->display().empty() || !context->capabilityFlags().test(fcitx::CapabilityFlag::ClientSideInputPanel);
}

bool ModernEngine::shouldUseModernUi(fcitx::InputContext *context) const {
    return !candidate_ui_owner_.empty() && wantsModernUi(context);
}

void ModernEngine::installInputPanelCallback(fcitx::InputContext *context) {
    auto &panel = context->inputPanel();
    if (!shouldUseModernUi(context)) {
        panel.setCustomInputPanelCallback({});
        if (wantsModernUi(context)) ensureCandidateUi();
        return;
    }

    if (!panel.customInputPanelCallback() && panel.candidateList()) {
        // Dismiss the native panel before routing subsequent updates to the popup.
        panel.reset();
        context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel, true);
    }
    panel.setCustomInputPanelCallback([this](fcitx::InputContext *input) {
        publish(input, state(input)->hasVisibleCandidates());
    });
}

void ModernEngine::handleCandidateUiOwner(const std::string &owner) {
    if (candidate_ui_owner_ == owner) return;
    candidate_ui_owner_ = owner;
    instance_->inputContextManager().foreachFocused([this](fcitx::InputContext *context) {
        if (instance_->inputMethod(context) == "modernime" && wantsModernUi(context) &&
            state(context)->hasVisibleCandidates()) {
            renderCandidates(context, true);
        }
        return true;
    });
}

namespace {

fcitx::CandidateLayoutHint ModernCandidateList::layoutHint() const {
    const auto preferred = CommonCandidateList::layoutHint();
    if (preferred != fcitx::CandidateLayoutHint::Horizontal || size() < 2) return preferred;

    // Budget 960 px at a 16 px Han font, leaving room for paging arrows.
    // Classic UI does not wrap. The engine cannot measure its font or screen.
    constexpr int maxColumns = 120;
    constexpr int labelColumns = 4;
    int columns = size() * labelColumns;
    for (int i = 0; i < size(); ++i) {
        const auto &text = candidate(i).text();
        for (size_t part = 0; part < text.size(); ++part) {
            for (const auto ch : fcitx::utf8::MakeUTF8CharRange(text.stringAt(part))) {
                columns += ch < 128 ? 1 : 2;
                if (columns > maxColumns) return fcitx::CandidateLayoutHint::Vertical;
            }
        }
    }
    return preferred;
}

void ModernCandidateList::setPage(int page) {
    const auto previous = currentPage();
    fcitx::CommonCandidateList::setPage(page);
    if (onPageChanged && currentPage() != previous) onPageChanged(*this);
}

} // namespace
} // namespace modernime
