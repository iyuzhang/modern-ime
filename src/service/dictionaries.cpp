#include "service/service.h"

#include "language-core/dictionary_files.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace modernime {
namespace {

QJsonObject dictionaryInfo(const std::filesystem::path &path, std::uintmax_t bytes, const QString &source) {
    return {{QStringLiteral("name"), QString::fromStdString(path.filename().string())},
            {QStringLiteral("path"), QString::fromStdString(path.string())},
            {QStringLiteral("source"), source},
            {QStringLiteral("size_kb"), static_cast<qint64>((bytes + 1023) / 1024)}};
}

} // namespace

QString Service::ListDictionaries() {
    QJsonArray dictionaries;
    for (const auto *path : {"/usr/share/libime/sc.dict", "/usr/share/libime/extb.dict"}) {
        std::error_code error;
        const auto bytes = std::filesystem::file_size(path, error);
        if (!error) dictionaries.append(dictionaryInfo(path, bytes, QStringLiteral("system")));
    }
    const auto userDirectory = paths_.data / "dicts";
    for (const auto &file : dictionaryFiles(userDirectory)) {
        auto info = dictionaryInfo(file.path, file.bytes, QStringLiteral("user"));
        info.insert(QStringLiteral("file_id"), QString::fromStdString(file.id));
        dictionaries.append(info);
    }
    for (const auto &file : dictionaryFiles(kSharedPinyinDirectory)) {
        dictionaries.append(dictionaryInfo(file.path, file.bytes, QStringLiteral("fcitx5")));
    }
    const QJsonObject result{{QStringLiteral("user_dict_dir"), QString::fromStdString(userDirectory.string())},
                             {QStringLiteral("dictionaries"), dictionaries}};
    return QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
}

bool Service::ReloadDictionaries() {
    emit DictionariesChanged();
    return true;
}

bool Service::DeleteDictionary(const QString &name) {
    if (!removeDictionaryFile(paths_.data / "dicts", name.toStdString(), std::nullopt)) return false;
    return ReloadDictionaries();
}

bool Service::DeleteDictionaryIfMatches(const QString &name, const QString &fileId) {
    if (fileId.isEmpty() || !removeDictionaryFile(paths_.data / "dicts", name.toStdString(), fileId.toStdString())) {
        return false;
    }
    return ReloadDictionaries();
}

} // namespace modernime
