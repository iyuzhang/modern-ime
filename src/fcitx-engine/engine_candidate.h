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
    ModernCandidate(ModernEngine *engine, Candidate candidate, size_t globalIndex, const PanelText &text)
        : CandidateWord(displayText(candidate, text)),
          engine_(engine),
          candidate_(std::move(candidate)),
          global_index_(globalIndex) {}

    void select(fcitx::InputContext *context) const override {
        engine_->selectCandidate(context, candidate_, global_index_);
    }

    const Candidate &candidate() const { return candidate_; }
    size_t globalIndex() const { return global_index_; }

private:
    static fcitx::Text displayText(const Candidate &candidate, const PanelText &text) {
        fcitx::Text label(candidate.text);
        if (candidate.source == CandidateSource::Correction) {
            label.append(" " + text.correctionLabel(), fcitx::TextFormatFlag::DontCommit);
        }
        return label;
    }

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

inline constexpr size_t kMaxContextScanBytes = 16 * 1024;
inline constexpr size_t kMaxLiteralScanBytes = 1024 * 1024;

inline bool allowsProseHints(fcitx::CapabilityFlags flags) {
    using fcitx::CapabilityFlag;
    static constexpr fcitx::CapabilityFlags restricted{
        CapabilityFlag::Terminal, CapabilityFlag::Email, CapabilityFlag::Url, CapabilityFlag::Digit,
        CapabilityFlag::Number, CapabilityFlag::Dialable, CapabilityFlag::PasswordOrSensitive,
    };
    return !flags.testAny(restricted);
}

inline bool allowsProseHints(const fcitx::InputContext *context) {
    return allowsProseHints(context->capabilityFlags());
}

inline bool hasCaret(const fcitx::InputContext *context) {
    if (!context->hasFocus() || isPrivateInput(context) ||
        !context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return false;
    const auto &surrounding = context->surroundingText();
    return surrounding.isValid() && surrounding.cursor() == surrounding.anchor();
}

inline std::optional<CaretPosition> caretPosition(const fcitx::InputContext *context,
                                                   size_t scanLimit = kMaxContextScanBytes,
                                                   std::optional<size_t> origin = std::nullopt) {
    if (!hasCaret(context)) return std::nullopt;
    const auto &surrounding = context->surroundingText();
    const std::string_view text = surrounding.text();
    const size_t cursor = origin.value_or(surrounding.cursor());
    if (cursor > surrounding.cursor()) return std::nullopt;
    size_t offset = cursor;
    // Skip scanning at the end of ASCII-only text. Bound UTF-8 traversal by
    // the input size or four bytes per character before the cursor.
    if (cursor && cursor != text.size()) {
        if (text.size() > scanLimit && cursor > scanLimit / 4) return std::nullopt;
        offset = static_cast<size_t>(fcitx::utf8::ncharByteLength(text.begin(), cursor));
        if (offset > text.size()) return std::nullopt;
    }
    return CaretPosition{cursor, offset, text.size() - offset, offset && text[offset - 1] == '\n'};
}

inline uint32_t characterBeforeCursor(const fcitx::InputContext *context, const std::optional<CaretPosition> &caret) {
    if (!caret || !caret->byte_offset) return fcitx::utf8::INVALID_CHAR;
    const std::string_view text = context->surroundingText().text();
    auto begin = caret->byte_offset - 1;
    while (begin && (text[begin] & 0xc0) == 0x80) --begin;
    return fcitx::utf8::getChar(text.substr(begin, caret->byte_offset - begin));
}

inline uint32_t characterBeforeCursor(const fcitx::InputContext *context) {
    return characterBeforeCursor(context, caretPosition(context));
}

} // namespace modernime
