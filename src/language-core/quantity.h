#pragma once

#include <string_view>

namespace modernime {

class PinyinEngine;
struct PinyinDecodeResult;

// Retains only the kind of number and a static set of plausible characters.
class QuantityHints {
public:
    QuantityHints() = default;
    explicit QuantityHints(std::string_view before, std::string_view after = {});

    static QuantityHints afterDigit();
    bool active() const { return kind_ != Kind::None; }
    std::string_view unitSymbol(std::string_view keys) const;
    void rank(PinyinDecodeResult &decoded, const PinyinEngine &engine, std::string_view keys) const;

private:
    enum class Kind { None, Unspecified, Integer, LargeInteger, Decimal, Ordinal };

    std::string_view usualCounter(std::string_view reading) const;
    bool isUnit(std::string_view word, std::string_view reading) const;

    Kind kind_ = Kind::None;
    std::string_view preferred_;
};

} // namespace modernime
