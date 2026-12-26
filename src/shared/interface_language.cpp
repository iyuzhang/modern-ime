#include "shared/interface_language.h"

#include "contracts/xdg.h"

#include <QFile>
#include <QFileInfo>
#include <QLocale>

namespace modernime {

QString interfaceLanguagePath() {
    return QString::fromStdString((xdgPaths().config / "interface-language").string());
}

bool prefersEnglishInterface() {
    QFile file(interfaceLanguagePath());
    const QFileInfo info(file);
    if (info.isFile() && !info.isSymLink() && info.size() <= 8 && file.open(QIODevice::ReadOnly)) {
        const auto value = file.read(8).trimmed();
        if (value == "en") return true;
        if (value == "zh") return false;
    }
    return QLocale::system().language() == QLocale::English;
}

} // namespace modernime
