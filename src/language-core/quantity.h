#pragma once

#include <string_view>

namespace modernime {

class PinyinEngine;
struct PinyinDecodeResult;

enum class NumberContext { None, Integer, Decimal };

// Classifies the number adjacent to the caret without retaining client text.
NumberContext numberBeforeCaret(std::string_view beforeCaret);

// Returns a conventional spelling for an exact lowercase unit or an empty view.
std::string_view unitSymbol(std::string_view keys);

// Moves complete unit homophones up without generating words absent from the decoder.
void preferQuantity(PinyinDecodeResult &decoded, const PinyinEngine &engine,
                    std::string_view keys, NumberContext context);

} // namespace modernime
