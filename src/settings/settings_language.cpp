#include "settings/settings_language.h"

#include "contracts/contracts.h"
#include "contracts/fcitx_bus.h"
#include "contracts/xdg.h"
#include "shared/interface_language.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusPendingCall>
#include <QFileInfo>
#include <QSaveFile>

namespace modernime {
namespace {

bool saveLanguage(bool english);
void notifyPanels();

} // namespace

SettingsLanguage::SettingsLanguage(QObject *parent) : QObject(parent) {
    if (translator_.load(QStringLiteral(":/i18n/modern-ime_en.qm")) && prefersEnglishInterface()) apply(true);
}

bool SettingsLanguage::available() const { return !translator_.isEmpty(); }
bool SettingsLanguage::english() const { return english_; }
QString SettingsLanguage::windowTitle() const { return tr("Modern IME 设置"); }

void SettingsLanguage::toggle() {
    if (!available()) return;
    const bool next = !english_;
    const bool saved = saveLanguage(next);
    apply(next);
    if (saved) notifyPanels();
    else emit saveFailed(tr("已切换界面语言，但无法保存选择。请检查设置目录权限。"));
}

void SettingsLanguage::apply(bool english) {
    if (english) QCoreApplication::installTranslator(&translator_);
    else QCoreApplication::removeTranslator(&translator_);
    english_ = english;
    emit changed();
}

namespace {

bool saveLanguage(bool english) {
    if (!ensureXdgDirectories(xdgPaths())) return false;
    const auto path = interfaceLanguagePath();
    if (QFileInfo(path).isSymLink()) return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) &&
           file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) &&
           file.write(english ? "en\n" : "zh\n") == 3 && file.commit();
}

void notifyPanels() {
    auto bus = QDBusConnection::sessionBus();
    auto reload = fcitxbus::controllerCall(QStringLiteral("ReloadAddonConfig"));
    reload << QStringLiteral("modernime");
    bus.asyncCall(reload);
    const auto service = QString::fromLatin1(CANDIDATE_UI_SERVICE);
    auto update = QDBusMessage::createMethodCall(service, QString::fromLatin1(CANDIDATE_UI_PATH), service,
                                                QStringLiteral("ReloadLanguage"));
    update.setAutoStartService(false);
    bus.asyncCall(update);
}

} // namespace
} // namespace modernime
