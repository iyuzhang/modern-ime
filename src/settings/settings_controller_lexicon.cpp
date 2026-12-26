#include "settings/settings_controller.h"

#include "contracts/contracts.h"
#include "contracts/xdg.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <optional>

namespace modernime {
namespace {

constexpr auto backupLimit = static_cast<qint64>(kMaxLexiconBackupBytes);

std::optional<qsizetype> backupEntryCount(const QByteArray &payload) {
    if (payload.isEmpty() || payload.size() > backupLimit || !payload.isValidUtf8()) return std::nullopt;
    const auto root = QJsonDocument::fromJson(payload).object();
    const auto entries = root.value(QStringLiteral("entries"));
    if (root.value(QStringLiteral("format")) != QStringLiteral("modern-ime-lexicon") ||
        root.value(QStringLiteral("version")).toInt() != static_cast<int>(kLexiconFormatVersion) ||
        !entries.isArray()) return std::nullopt;
    return entries.toArray().size();
}

bool saveBackup(const QString &path, const QByteArray &payload) {
    if (!ensureXdgDirectories(xdgPaths()) || QFileInfo(path).isSymLink()) return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) &&
           file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) &&
           file.write(payload) == payload.size() && file.commit();
}

} // namespace

QVariantList SettingsController::lexemes() const { return lexemes_; }
QVariantList SettingsController::dictionaries() const { return dictionaries_; }
QString SettingsController::userDictDir() const { return user_dict_dir_; }
QString SettingsController::backupPath() const {
    return QString::fromStdString((xdgPaths().data / "lexicon-backup.json").string());
}

void SettingsController::searchLexemes(const QString &query) {
    if (!connected()) return;
    const auto id = ++lexeme_request_;
    request(QStringLiteral("ListLexemes"), {query.trimmed()}, [this, id](const QVariant &reply) {
        if (id != lexeme_request_) return;
        const auto entries = QJsonDocument::fromJson(reply.toString().toUtf8()).object().value(QStringLiteral("entries"));
        if (!entries.isArray()) {
            emit notification(tr("无法读取个人词库，未更新列表。请检查服务和词库状态。"), true);
            return;
        }
        lexemes_ = entries.toArray().toVariantList();
        emit lexemesChanged();
    });
}

void SettingsController::addLexeme(const QString &reading, const QString &output, bool pinned) {
    const auto input = QJsonDocument(QJsonObject{{QStringLiteral("reading"), reading.trimmed().toLower()},
                                                 {QStringLiteral("output"), output},
                                                 {QStringLiteral("pinned"), pinned},
                                                 {QStringLiteral("kind"), QStringLiteral("manual")}})
                           .toJson(QJsonDocument::Compact);
    submit(QStringLiteral("UpsertLexeme"), {QString::fromUtf8(input)}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        if (reply.toString().isEmpty()) {
            emit notification(tr("未能添加词条，请检查读音、输出长度和词库状态。"), true);
            return;
        }
        emit lexemeAdded();
        emit notification(tr("已保存个人词条。"));
    });
}

void SettingsController::deleteLexeme(qlonglong id, const QString &reading, const QString &output) {
    submit(QStringLiteral("DeleteLexemeIfMatches"), {id, reading, output}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        const bool ok = reply.toBool();
        if (!ok) emit lexiconUpdated();
        emit notification(ok ? tr("已删除个人词条。")
                             : tr("未删除。词条可能已变化，请核对最新列表和词库状态。"), !ok);
    });
}

void SettingsController::clearLearned() {
    changeLexicon(QStringLiteral("ClearLearned"), {}, tr("已清空学习记录和中英文偏好。"));
}

void SettingsController::exportLexiconToBackup() {
    submit(QStringLiteral("ExportLexicon"), {}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        const auto payload = reply.toString().toUtf8();
        const auto count = backupEntryCount(payload);
        if (!count) {
            emit notification(tr("未能读取完整词库，未写入备份。请检查词库状态和文件大小。"), true);
            return;
        }
        if (*count == 0) {
            emit notification(tr("个人词库为空，未写入备份。"), true);
            return;
        }
        if (!saveBackup(backupPath(), payload)) {
            emit notification(tr("备份写入失败，请检查目录权限和磁盘空间。"), true);
            return;
        }
        emit notification(tr("已备份 %1 条个人词条。").arg(*count));
    });
}

void SettingsController::importLexiconFromBackup() {
    const auto path = backupPath();
    const QFileInfo info(path);
    QFile file(path);
    if (!info.isFile() || info.isSymLink() || !file.open(QIODevice::ReadOnly)) {
        emit notification(tr("无法读取 lexicon-backup.json，请将可信的备份文件放入数据目录。"), true);
        return;
    }
    const auto bytes = file.read(backupLimit + 1);
    if (file.error() != QFileDevice::NoError || !backupEntryCount(bytes)) {
        emit notification(tr("未导入。请检查备份格式，文件应不超过 %1 MiB。").arg(backupLimit / 1024 / 1024), true);
        return;
    }
    submit(QStringLiteral("ImportLexicon"), {QString::fromUtf8(bytes)}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        const bool ok = reply.toBool();
        emit notification(ok ? tr("已合并备份，原有词条保持不变。")
                             : tr("导入失败，请检查备份内容和个人词库状态。"), !ok);
    });
}

void SettingsController::refreshDictionaries() {
    if (!connected()) return;
    request(QStringLiteral("ListDictionaries"), {}, [this](const QVariant &reply) {
        const auto snapshot = QJsonDocument::fromJson(reply.toString().toUtf8()).object();
        const auto entries = snapshot.value(QStringLiteral("dictionaries"));
        if (!entries.isArray()) {
            emit notification(tr("无法读取扩展词库列表，请稍后重试。"), true);
            return;
        }
        dictionaries_ = entries.toArray().toVariantList();
        user_dict_dir_ = snapshot.value(QStringLiteral("user_dict_dir")).toString();
        emit dictionariesChanged();
    });
}

void SettingsController::deleteDictionary(const QString &name, const QString &fileId) {
    if (fileId.isEmpty()) return;
    submit(QStringLiteral("DeleteDictionaryIfMatches"), {name, fileId}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        const bool ok = reply.toBool();
        if (!ok) refreshDictionaries();
        emit notification(ok ? tr("已移除扩展词库。")
                             : tr("未移除。文件可能已更改或正在使用，请核对最新列表后再试。"), !ok);
    });
}

void SettingsController::reloadDictionaries() {
    changeLexicon(QStringLiteral("ReloadDictionaries"), {}, tr("已通知输入法重新加载词库。"));
}

void SettingsController::onLexiconChanged() {
    emit lexiconUpdated();
}

void SettingsController::changeLexicon(const QString &method, const QVariantList &args, const QString &success) {
    submit(method, args, [this, success](const QVariant &reply) {
        if (!reply.isValid()) return;
        const bool ok = reply.toBool();
        emit notification(ok ? success : tr("操作失败，请检查词库状态和文件权限。"), !ok);
    });
}

} // namespace modernime
