#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputpanel.h>

#include <cstdlib>
#include <string_view>

namespace modernime {
namespace {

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

void setPreedit(fcitx::InputPanel &panel, const CompositionState &current, bool segmented) {
    const bool editing = current.buffer_cursor < current.buffer.size();
    const auto &buffer = segmented && !editing ? current.segmented_preedit : current.buffer;
    const int cursor = static_cast<int>(current.selected_text.size() + (editing ? current.buffer_cursor : buffer.size()));
    fcitx::Text preedit(current.selected_text + buffer);
    preedit.setCursor(cursor);
    panel.setPreedit(preedit);

    // Fcitx and clients may commit this string on focus loss. Keep display
    // segmentation and expanded Shuangpin syllables in the panel only.
    fcitx::Text client;
    if (!current.selected_text.empty()) client.append(current.selected_text, fcitx::TextFormatFlag::Underline);
    if (!current.buffer.empty()) client.append(current.buffer, fcitx::TextFormatFlag::Underline);
    client.setCursor(static_cast<int>(current.selected_text.size() + current.buffer_cursor));
    panel.setClientPreedit(client);
}

} // namespace

void ModernEngine::renderCandidates(fcitx::InputContext *context, bool preservePosition) {
    const auto *current = state(context);
    auto list = std::make_unique<fcitx::CommonCandidateList>();
    list->setPageSize(current->candidate_page_size);
    list->setLabels({"1. ", "2. ", "3. ", "4. ", "5. ", "6. ", "7. ", "8. ", "9. "});
    list->setCursorKeepInSamePage(true);
    list->setCursorPositionAfterPaging(fcitx::CursorPositionAfterPaging::ResetToFirst);
    list->setLayoutHint(current->candidate_layout == CandidateLayout::Vertical
                            ? fcitx::CandidateLayoutHint::Vertical
                            : fcitx::CandidateLayoutHint::Horizontal);
    for (size_t i = 0; i < current->candidates.size(); ++i) {
        list->append<ModernCandidate>(this, current->candidates[i], i);
    }
    if (list->size() > 0) list->setGlobalCursorIndex(0);

    auto &panel = context->inputPanel();
    if (preservePosition) restorePosition(*list, panel.candidateList());
    installInputPanelCallback(context);
    setPreedit(panel, *current, config_.show_segmented_preedit);
    panel.setCandidateList(std::move(list));
    context->updatePreedit();
    refreshInputPanel(context);
}

void ModernEngine::refreshInputPanel(fcitx::InputContext *context) {
    if (shouldUseModernUi(context)) {
        context->inputPanel().setAuxUp(fcitx::Text{});
    } else {
        context->inputPanel().setAuxUp(fcitx::Text("[" + modeBadge(state(context)) + "] "));
        publish(context, false);
    }
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

bool ModernEngine::wantsModernUi(fcitx::InputContext *context) const {
    if (isPrivateInput(context) || config_.candidate_ui_mode == CandidateUiMode::Native) return false;
    if (config_.candidate_ui_mode == CandidateUiMode::Modern) return true;
    if (isWaylandFrontend(context)) return false;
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

} // namespace modernime
