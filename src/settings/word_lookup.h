#pragma once

#include <QObject>
#include <QQuickItem>
#include <QThreadPool>
#include <QVariantList>

#include <memory>

namespace modernime {

class LanguageCore;

// Runs default full-pinyin lookups without reading the user's dictionary or starting Fcitx.
class WordLookup final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString spelling READ spelling NOTIFY changed)
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool invalid READ invalid NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)

public:
    explicit WordLookup(QObject *parent = nullptr);
    ~WordLookup() override;

    QString spelling() const { return spelling_; }
    QVariantList candidates() const { return candidates_; }
    bool busy() const { return status_ == Status::Searching; }
    bool invalid() const { return status_ == Status::Invalid; }
    bool failed() const { return status_ == Status::Failed; }

    Q_INVOKABLE void prepareEditor(QQuickItem *editor) const;
    Q_INVOKABLE void query(const QString &keys);
    Q_INVOKABLE void close();
    Q_INVOKABLE bool copy(int index) const;

signals:
    void changed();

private:
    void reset();
    void decode(quint64 id, const QString &keys);

    quint64 request_ = 0;
    QString spelling_;
    QVariantList candidates_;
    enum class Status { Idle, Searching, Invalid, Failed };
    Status status_ = Status::Idle;

    // Access the decoder only on the single worker until it drains on shutdown.
    std::unique_ptr<LanguageCore> decoder_;
    QThreadPool worker_;
};

} // namespace modernime
