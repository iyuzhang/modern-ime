#pragma once

#include <QObject>
#include <QVariantMap>

#include <functional>
#include <memory>

class QDBusMessage;
class QLockFile;

namespace modernime {

class ClassicColors final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool writing READ writing NOTIFY changed)
    Q_PROPERTY(bool separateDark READ separateDark NOTIFY changed)
    Q_PROPERTY(bool canRestore READ canRestore NOTIFY changed)
    Q_PROPERTY(QString appliedId READ appliedId NOTIFY changed)

public:
    explicit ClassicColors(QObject *parent = nullptr);
    ~ClassicColors() override;

    bool available() const;
    bool busy() const;
    bool writing() const;
    bool separateDark() const;
    bool canRestore() const;
    QString appliedId() const;

public slots:
    void refresh();
    void apply(const QVariantMap &palette);
    void restore();

signals:
    void changed();
    void finished(bool success, const QString &message);

private:
    using ReadCallback = std::function<void(const QString &, const QVariantMap &)>;
    using ReplyCallback = std::function<void(const QDBusMessage &)>;

    void request(const QDBusMessage &message, ReplyCallback callback);
    void read(ReadCallback callback);
    void readPanel(const QString &owner, ReadCallback callback);
    void update(const QString &owner, const QVariantMap &values);
    void change(const QVariantMap &palette, bool restoring);
    void write(const QVariantMap &values, bool restoring);
    void finish(bool success, const QString &message);

    QString owner_;
    QVariantMap current_;
    QVariantMap original_;
    std::unique_ptr<QLockFile> lock_;
    bool busy_ = false;
    bool writing_ = false;
};

} // namespace modernime
