#pragma once

#include <QObject>
#include <QTranslator>

namespace modernime {

class SettingsLanguage final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool english READ english NOTIFY changed)

public:
    explicit SettingsLanguage(QObject *parent = nullptr);
    bool available() const;
    bool english() const;
    QString windowTitle() const;

public slots:
    void toggle();

signals:
    void changed();
    void saveFailed(const QString &message);

private:
    void apply(bool english);
    QTranslator translator_;
    bool english_ = false;
};

} // namespace modernime
