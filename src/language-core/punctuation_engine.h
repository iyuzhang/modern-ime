#pragma once

#include "contracts/contracts.h"

#include <optional>
#include <string>

namespace modernime {

struct PunctuationContext {
    PunctuationMode mode = PunctuationMode::Smart;
    InputMode input_mode = InputMode::Auto;
    bool terminal = false;
    bool url = false;
    bool email = false;
    bool code_context = false;
    bool after_ascii_word = false;
    bool after_digit = false;
};

// Maps ASCII punctuation keys to Chinese full-width punctuation according to
// mode, input context, and paired quotation mark state.
class PunctuationEngine {
public:
    // Maps an ASCII punctuation character to its Chinese counterpart when
    // appropriate, or returns std::nullopt to keep ASCII punctuation.
    std::optional<std::string> map(char ascii, const PunctuationContext &context);

    // Resets paired quotation mark tracking when composition focus resets.
    void resetQuotes();

    // Reports whether the given character has a Chinese punctuation mapping.
    static bool isMappable(char ascii);

private:
    bool shouldUseChinese(char ascii, const PunctuationContext &context) const;

    bool double_quote_open_ = false;
    bool single_quote_open_ = false;
};

} // namespace modernime
