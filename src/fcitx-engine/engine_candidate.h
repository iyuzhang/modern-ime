#pragma once

#include "fcitx-engine/engine.h"
#include "language-core/han.h"

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/utf8.h>

#include <cctype>
#include <string>

namespace modernime {

class ModernCandidate final : public fcitx::CandidateWord {
public:
    ModernCandidate(ModernEngine *engine, Candidate candidate, size_t globalIndex = 0)
        : CandidateWord(fcitx::Text(candidate.text)),
          engine_(engine),
          candidate_(std::move(candidate)),
          global_index_(globalIndex) {}

    void select(fcitx::InputContext *context) const override {
        engine_->selectCandidate(context, candidate_, global_index_);
    }

    const Candidate &candidate() const { return candidate_; }
    size_t globalIndex() const { return global_index_; }

private:
    ModernEngine *engine_;
    Candidate candidate_;
    size_t global_index_ = 0;
};

inline const std::string &canonicalTextOf(const Candidate &candidate) {
    return candidate.canonical_text.empty() ? candidate.text : candidate.canonical_text;
}

inline const Candidate *candidateDataAt(const std::shared_ptr<fcitx::CandidateList> &list, int index) {
    if (!list || index < 0 || index >= list->size()) return nullptr;
    const auto *modern = dynamic_cast<const ModernCandidate *>(&list->candidate(index));
    return modern ? &modern->candidate() : nullptr;
}

inline bool isShiftKey(const fcitx::Key &key) {
    return key.sym() == FcitxKey_Shift_L || key.sym() == FcitxKey_Shift_R;
}

inline bool hasShortcutModifier(const fcitx::KeyEvent &event) {
    using fcitx::KeyState;
    constexpr fcitx::KeyStates kModifiers{
        KeyState::Ctrl, KeyState::Alt, KeyState::Super, KeyState::Super2,
        KeyState::Hyper, KeyState::Hyper2, KeyState::Meta,
    };
    return (event.key().states() | event.rawKey().states() | event.origKey().states()).testAny(kModifiers);
}

inline bool samePhysicalKey(const fcitx::Key &first, const fcitx::Key &second) {
    if (first.code() && second.code()) return first.code() == second.code();
    return first.sym() == second.sym();
}

inline bool isRepeatedKey(const fcitx::KeyEvent &event) {
    return (event.key().states() | event.rawKey().states() | event.origKey().states()).test(fcitx::KeyState::Repeat);
}

inline bool isPrivateInput(const fcitx::InputContext *context) {
    return context->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive);
}

inline uint32_t characterBeforeCursor(const fcitx::InputContext *context) {
    if (isPrivateInput(context)) return fcitx::utf8::INVALID_CHAR;
    const auto &surrounding = context->surroundingText();
    // Bound surrounding-text scanning on the key-event hot path.
    if (!surrounding.isValid() || surrounding.cursor() == 0 || surrounding.text().size() > 16 * 1024) {
        return fcitx::utf8::INVALID_CHAR;
    }
    size_t index = 0;
    uint32_t previous = fcitx::utf8::INVALID_CHAR;
    for (const auto character : fcitx::utf8::MakeUTF8CharRange(surrounding.text())) {
        if (index++ >= surrounding.cursor()) break;
        previous = character;
    }
    return previous;
}

} // namespace modernime
