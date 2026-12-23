#pragma once

#include <string_view>

namespace modernime {

class PinyinEngine;
struct PinyinDecodeResult;

enum class NumberContext { None, Integer, Decimal };

// Classifies the number adjacent to the caret without retaining client text.
NumberContext numberBeforeCaret(std::string_view beforeCaret);

// Moves complete unit homophones up without generating words absent from the decoder.
void preferQuantity(PinyinDecodeResult &decoded, const PinyinEngine &engine,
                    std::string_view keys, NumberContext context);

} // namespace modernime
