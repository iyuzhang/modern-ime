#include "contracts/logging.h"
#include "contracts/xdg.h"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>
#include <mutex>

namespace modernime {
namespace {

void writeLog(const QString &level, std::string_view component, std::string_view message);

} // namespace

void logInfo(std::string_view component, std::string_view message) {
    writeLog(QStringLiteral("info"), component, message);
}

void logError(std::string_view component, std::string_view message) {
    writeLog(QStringLiteral("error"), component, message);
}

namespace {

void writeLog(const QString &level, std::string_view component, std::string_view message) {
    const auto line = QJsonDocument(QJsonObject{
        {QStringLiteral("ts"), QDateTime::currentMSecsSinceEpoch()},
        {QStringLiteral("level"), level},
        {QStringLiteral("component"), QString::fromUtf8(component.data(), component.size())},
        {QStringLiteral("message"), QString::fromUtf8(message.data(), message.size())},
    }).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, line.size(), stderr);

    const auto path = xdgPaths().state / "modern-ime.jsonl";
    static std::mutex rotation;
    std::scoped_lock lock(rotation);
    if (userFileState(path) == UserFileState::Unavailable) return;
    const auto filename = QString::fromStdString(path.string());
    QFile file(filename);
    if (file.size() >= 1024 * 1024) {
        const auto archive = path.string() + ".1";
        if (userFileState(archive) == UserFileState::Unavailable) return;
        const auto previous = QString::fromStdString(archive);
        QFile::remove(previous);
        if (!file.rename(previous)) return;
        file.setFileName(filename);
    }
    if (file.open(QIODevice::WriteOnly | QIODevice::Append, QFile::ReadOwner | QFile::WriteOwner)) {
        file.write(line);
    }
}

} // namespace
} // namespace modernime
