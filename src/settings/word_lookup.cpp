#include "settings/word_lookup.h"
#include "language-core/language_core.h"
#include "shared/candidate_items.h"

#include <QClipboard>
#include <QGuiApplication>

#include <algorithm>

namespace modernime {

WordLookup::WordLookup(QObject *parent) : QObject(parent) {
    worker_.setMaxThreadCount(1);
}

WordLookup::~WordLookup() {
    worker_.clear();
    worker_.waitForDone();
}

void WordLookup::query(const QString &keys) {
    reset();
    failed_ = keys.size() > 64 || !std::all_of(keys.cbegin(), keys.cend(), [](QChar ch) {
        return ch.unicode() >= 0x21 && ch.unicode() <= 0x7e;
    });
    busy_ = !failed_ && !keys.isEmpty();
    if (busy_) worker_.start([this, id = request_, keys] { decode(id, keys); });
    emit changed();
}

void WordLookup::close() {
    reset();
    worker_.start([this] { decoder_.reset(); });
    emit changed();
}

bool WordLookup::copy(int index) const {
    if (index < 0 || index >= candidates_.size()) return false;
    const auto text = candidates_.at(index).toMap().value(QStringLiteral("text")).toString();
    if (text.isEmpty()) return false;
    QGuiApplication::clipboard()->setText(text);
    return true;
}

void WordLookup::reset() {
    ++request_;
    worker_.clear();
    busy_ = false;
    failed_ = false;
    spelling_.clear();
    candidates_.clear();
}

void WordLookup::decode(quint64 id, const QString &keys) {
    QString spelling;
    QVariantList candidates;
    bool failed = false;
    try {
        if (!decoder_) decoder_ = std::make_unique<LanguageCore>(":memory:");
        failed = !decoder_->ready();
        if (!failed) {
            const auto result = decoder_->query(keys.toStdString(), 5);
            spelling = QString::fromStdString(result.segmented_preedit);
            candidates = candidateItems(result.candidates);
        }
    } catch (const std::exception &) {
        decoder_.reset();
        failed = true;
    }

    QMetaObject::invokeMethod(this, [this, id, spelling, candidates, failed] {
        if (id != request_) return;
        busy_ = false;
        failed_ = failed;
        spelling_ = spelling;
        candidates_ = candidates;
        emit changed();
    }, Qt::QueuedConnection);
}

} // namespace modernime
