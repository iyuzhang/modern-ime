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

QJsonObject extraDictionaryInfo(const DictionaryFile &file, bool user) {
    auto info = dictionaryInfo(file.path, file.bytes, user ? QStringLiteral("user") : QStringLiteral("fcitx5"));
    if (user) info.insert(QStringLiteral("file_id"), QString::fromStdString(file.id));
    if (!file.pack.empty()) info.insert(QStringLiteral("pack"), QString::fromStdString(file.pack));
    return info;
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
    for (const auto &file : dictionaryFiles(userDirectory)) dictionaries.append(extraDictionaryInfo(file, true));
    for (const auto &file : dictionaryFiles(kSharedPinyinDirectory)) {
        dictionaries.append(extraDictionaryInfo(file, false));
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
