#include "settings/classic_colors.h"

#include "contracts/fcitx_bus.h"
#include "contracts/fcitx_layout.h"
#include "contracts/xdg.h"
#include "settings/classic_theme.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>

namespace modernime {
namespace {

const auto kConfigUri = QStringLiteral("fcitx://config/addon/classicui");
const auto kTheme = QStringLiteral("Theme");
const auto kDarkTheme = QStringLiteral("DarkTheme");
const auto kPrefix = QStringLiteral("modern-ime-");

std::filesystem::path historyPath();
QVariantMap readSelection(const QDBusMessage &message);
QVariantMap previousSelection(const QVariantMap &current);
QVariantMap withPalette(QVariantMap values, const QString &name);
bool saveSelection(const QVariantMap &original, const QString &name, const QString &previous = {});
bool validName(const QString &name);

} // namespace

ClassicColors::ClassicColors(QObject *parent) : QObject(parent) {}
ClassicColors::~ClassicColors() = default;

bool ClassicColors::available() const { return !current_.isEmpty(); }
bool ClassicColors::busy() const { return busy_; }
bool ClassicColors::writing() const { return writing_; }
bool ClassicColors::separateDark() const { return current_.contains(kDarkTheme); }
bool ClassicColors::canRestore() const { return !original_.isEmpty(); }

QString ClassicColors::appliedId() const {
    const auto name = current_.value(kTheme).toString();
    if (!name.startsWith(kPrefix) || current_ != withPalette(current_, name)) return {};
    return name.mid(kPrefix.size());
}

void ClassicColors::refresh() {
    if (busy_) return;
    busy_ = true;
    emit changed();
    read([this](const QString &owner, const QVariantMap &values) {
        update(owner, values);
        busy_ = false;
        emit changed();
    });
}

void ClassicColors::apply(const QVariantMap &palette) { change(palette, false); }
void ClassicColors::restore() { change({}, true); }

void ClassicColors::request(const QDBusMessage &message, ReplyCallback callback) {
    auto bus = QDBusConnection::sessionBus();
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, 1'500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [callback = std::move(callback)](QDBusPendingCallWatcher *call) {
                call->deleteLater();
                callback(call->reply());
            });
}

void ClassicColors::read(ReadCallback callback) {
    // Resolve the unique owner explicitly. Some Qt versions omit the sender on a method reply.
    const auto dbus = QStringLiteral("org.freedesktop.DBus");
    auto lookup = QDBusMessage::createMethodCall(dbus, QStringLiteral("/org/freedesktop/DBus"), dbus,
                                                 QStringLiteral("GetNameOwner"));
    lookup << fcitxbus::kService;
    request(lookup, [this, callback](const QDBusMessage &reply) {
        const auto owner = reply.arguments().value(0).toString();
        if (reply.type() != QDBusMessage::ReplyMessage || !owner.startsWith(':')) {
            callback({}, {});
            return;
        }
        readPanel(owner, callback);
    });
}

void ClassicColors::readPanel(const QString &owner, ReadCallback callback) {
    const auto ui = fcitxbus::controllerCall(QStringLiteral("CurrentUI"), owner);
    request(ui, [this, owner, callback](const QDBusMessage &reply) {
        if (reply.type() != QDBusMessage::ReplyMessage ||
            reply.arguments().value(0).toString() != QStringLiteral("classicui")) {
            callback({}, {});
            return;
        }
        auto query = fcitxbus::controllerCall(QStringLiteral("GetConfig"), owner);
        query << kConfigUri;
        request(query, [owner, callback](const QDBusMessage &message) {
            callback(owner, readSelection(message));
        });
    });
}

void ClassicColors::update(const QString &owner, const QVariantMap &values) {
    owner_ = owner;
    current_ = values;
    original_ = previousSelection(values);
}

void ClassicColors::change(const QVariantMap &palette, bool restoring) {
    if (busy_ || !available() || (restoring && !canRestore())) return;
    busy_ = writing_ = true;
    emit changed();
    const auto paths = xdgPaths();
    lock_ = std::make_unique<QLockFile>(QString::fromStdString(historyPath().string()) + QStringLiteral(".lock"));
    if (!ensureXdgDirectories(paths) || !lock_->tryLock()) {
        finish(false, tr("无法锁定配色记录，请关闭其他设置窗口并检查目录权限。"));
        return;
    }

    // Recheck the owner and both color slots after confirmation. Preserve edits made elsewhere.
    read([this, palette, restoring, paths](const QString &owner, const QVariantMap &values) {
        if (owner != owner_ || values != current_ || previousSelection(values) != original_) {
            update(owner, values);
            finish(false, tr("Fcitx 面板或配色已变化。本次未更改，请核对后重试。"));
            return;
        }
        if (!matchesClassicColors(current_, true)) {
            finish(false, tr("无法确认磁盘上的 Fcitx 配置。请在 Fcitx 配置中手动选择配色。"));
            return;
        }
        if (restoring) {
            write(original_, true);
            return;
        }
        const auto exported = exportClassicTheme(palette, QString::fromStdString(paths.data.parent_path().string()));
        const auto state = exported.value(QStringLiteral("state")).toString();
        if (state != QStringLiteral("created") && state != QStringLiteral("unchanged")) {
            finish(false, tr("无法导出配色。请检查目录权限或同名主题，已有文件未被覆盖。"));
            return;
        }
        const auto name = kPrefix + palette.value(QStringLiteral("id")).toString();
        const auto next = withPalette(current_, name);
        if (next == current_) {
            finish(true, tr("Fcitx 已在使用此配色。"));
            return;
        }
        // Keep undo valid for either outcome if Fcitx exits after receiving the request.
        const auto previous = canRestore() ? current_.value(kTheme).toString() : QString{};
        if (!saveSelection(canRestore() ? original_ : current_, name, previous)) {
            finish(false, tr("未能保存原配色记录，Fcitx 设置未更改。"));
            return;
        }
        write(next, false);
    });
}

void ClassicColors::write(const QVariantMap &values, bool restoring) {
    // Send only the color fields. Fcitx owns the configuration file and its other settings.
    auto change = fcitxbus::controllerCall(QStringLiteral("SetConfig"), owner_);
    change << kConfigUri << QVariant::fromValue(QDBusVariant(values));
    request(change, [this, values, restoring](const QDBusMessage &reply) {
        const bool accepted = reply.type() == QDBusMessage::ReplyMessage;
        read([this, values, restoring, accepted](const QString &owner, const QVariantMap &actual) {
            const bool verified = accepted && owner == owner_ && actual == values && matchesClassicColors(values, false);
            if (verified && restoring && userFileState(historyPath()) == UserFileState::Regular) {
                QFile::remove(QString::fromStdString(historyPath().string()));
            } else if (verified && !restoring && canRestore()) {
                saveSelection(original_, values.value(kTheme).toString());
            }
            update(owner, actual);
            if (!verified) {
                finish(false, tr("无法确认 Fcitx 是否已保存配色，请在 Fcitx 配置中核对。"));
                return;
            }
            finish(true, restoring ? tr("已还原原来的 Fcitx 配色。若面板未更新，请重新打开应用。")
                                   : tr("已应用到 Fcitx 经典界面。若面板未更新，请重新打开应用。"));
        });
    });
}

void ClassicColors::finish(bool success, const QString &message) {
    lock_.reset();
    busy_ = writing_ = false;
    emit changed();
    emit finished(success, message);
}

namespace {

std::filesystem::path historyPath() { return xdgPaths().state / "classic-colors.json"; }

QVariantMap readSelection(const QDBusMessage &message) {
    if (message.type() != QDBusMessage::ReplyMessage) return {};
    const auto raw = message.arguments().value(0).value<QDBusVariant>().variant();
    const auto config = qdbus_cast<QVariantMap>(raw);
    const auto theme = config.value(kTheme).toString();
    if (!validName(theme)) return {};
    QVariantMap result{{kTheme, theme}};
    if (config.value(QStringLiteral("UseDarkTheme")).toBool()) {
        const auto dark = config.value(kDarkTheme).toString();
        if (!validName(dark)) return {};
        result.insert(kDarkTheme, dark);
    }
    return result;
}

QVariantMap previousSelection(const QVariantMap &current) {
    if (current.isEmpty() || userFileState(historyPath()) != UserFileState::Regular) return {};
    QFile file(QString::fromStdString(historyPath().string()));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4'096) return {};
    const auto record = QJsonDocument::fromJson(file.read(4'096)).object();
    const auto name = current.value(kTheme).toString();
    if (!name.startsWith(kPrefix) || current != withPalette(current, name)) return {};
    if (name != record.value(QStringLiteral("applied")).toString() &&
        name != record.value(QStringLiteral("previous")).toString()) return {};
    const auto original = record.value(QStringLiteral("original")).toObject().toVariantMap();
    if (original.keys() != current.keys() || original == current) return {};
    for (const auto &value : original) {
        if (value.typeId() != QMetaType::QString || !validName(value.toString())) return {};
    }
    return original;
}

QVariantMap withPalette(QVariantMap values, const QString &name) {
    for (auto &value : values) value = name;
    return values;
}

bool saveSelection(const QVariantMap &original, const QString &name, const QString &previous) {
    if (userFileState(historyPath()) == UserFileState::Unavailable) return false;
    QJsonObject record{{QStringLiteral("original"), QJsonObject::fromVariantMap(original)},
                       {QStringLiteral("applied"), name}};
    if (!previous.isEmpty()) record.insert(QStringLiteral("previous"), previous);
    const auto bytes = QJsonDocument(record).toJson(QJsonDocument::Compact);
    QSaveFile file(QString::fromStdString(historyPath().string()));
    return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
           file.write(bytes) == bytes.size() && file.commit();
}

bool validName(const QString &name) {
    if (name.isEmpty() || name.size() > 128 || name == "." || name == "..") return false;
    for (const auto ch : name) {
        if (!ch.isPrint() || ch == '/' || ch == '\\') return false;
    }
    return true;
}

} // namespace
} // namespace modernime
