#include "settings/settings_language.h"

#include "contracts/xdg.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>

namespace modernime {
namespace {

QString preferencePath();
bool preferEnglish();
bool saveLanguage(bool english);

} // namespace

SettingsLanguage::SettingsLanguage(QObject *parent) : QObject(parent) {
    if (translator_.load(QStringLiteral(":/i18n/modern-ime_en.qm")) && preferEnglish()) apply(true);
}

bool SettingsLanguage::available() const { return !translator_.isEmpty(); }
bool SettingsLanguage::english() const { return english_; }
QString SettingsLanguage::windowTitle() const { return tr("Modern IME 设置"); }

void SettingsLanguage::toggle() {
    if (!available()) return;
    const bool next = !english_;
    const bool saved = saveLanguage(next);
    apply(next);
    if (!saved) emit saveFailed(tr("已切换界面语言，但无法保存选择。请检查设置目录权限。"));
}

void SettingsLanguage::apply(bool english) {
    if (english) QCoreApplication::installTranslator(&translator_);
    else QCoreApplication::removeTranslator(&translator_);
    english_ = english;
    emit changed();
}

namespace {

QString preferencePath() {
    return QString::fromStdString((xdgPaths().config / "interface-language").string());
}

bool preferEnglish() {
    QFile file(preferencePath());
    const QFileInfo info(file);
    if (info.isFile() && !info.isSymLink() && info.size() <= 8 && file.open(QIODevice::ReadOnly)) {
        const auto value = file.read(8).trimmed();
        if (value == "en") return true;
        if (value == "zh") return false;
    }
    return QLocale::system().language() == QLocale::English;
}

bool saveLanguage(bool english) {
    if (!ensureXdgDirectories(xdgPaths())) return false;
    const auto path = preferencePath();
    if (QFileInfo(path).isSymLink()) return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) &&
           file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) &&
           file.write(english ? "en\n" : "zh\n") == 3 && file.commit();
}

} // namespace
} // namespace modernime
