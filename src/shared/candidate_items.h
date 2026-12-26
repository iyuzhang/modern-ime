#pragma once

#include "contracts/contracts.h"

#include <QVariantList>

namespace modernime {

inline QVariantList candidateItems(const std::vector<Candidate> &items, bool showAllTags = false) {
    QVariantList result;
    result.reserve(static_cast<qsizetype>(items.size()));
    int index = 0;
    for (const auto &candidate : items) {
        const bool showTag = showAllTags || candidate.literal || candidate.pinned ||
                             (!candidate.annotation.empty() && candidate.annotation != "拼音" &&
                              candidate.annotation != "个人词库" && candidate.annotation != "表情");
        const auto text = QString::fromStdString(candidate.text);
        const bool pictograph = candidate.annotation == "表情" ||
                                (text.size() >= 2 && text.front().isHighSurrogate() && text.at(1).isLowSurrogate() &&
                                 QChar::surrogateToUcs4(text.front(), text.at(1)) >= 0x1F000 &&
                                 QChar::surrogateToUcs4(text.front(), text.at(1)) <= 0x1FAFF);
        result.push_back(QVariantMap{
            {QStringLiteral("number"), index++ + 1},
            {QStringLiteral("text"), text},
            {QStringLiteral("emoji"), pictograph},
            {QStringLiteral("annotation"), showTag ? QString::fromUtf8(candidate.annotation) : QString{}},
            {QStringLiteral("pinned"), candidate.pinned},
        });
    }
    return result;
}

} // namespace modernime
