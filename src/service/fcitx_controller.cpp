#include "service/fcitx_controller.h"

#include "contracts/fcitx_bus.h"
#include "contracts/fcitx_layout.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>

#include <algorithm>
#include <optional>

namespace modernime {
namespace {

using Item = QPair<QString, QString>;
using Items = QList<Item>;

struct Group {
    QString name;
    QString layout;
    Items items;

    bool containsModernIme() const;
    bool operator==(const Group &) const = default;
};

class Controller {
public:
    Controller();
    bool running() const;
    QString query(const QString &method, const QVariantList &args = {}) const;
    bool registered() const;
    std::optional<Group> currentGroup() const;
    bool saveGroup(const Group &group, bool protectLayout) const;
    void reload() const;

private:
    QDBusMessage request(const QString &method, const QVariantList &args) const;
    QDBusMessage call(const QString &method, const QVariantList &args = {}) const;

    QDBusConnection bus_{QDBusConnection::sessionBus()};
    QString owner_;
};

} // namespace

FcitxStatus fcitxStatus() {
    const Controller controller;
    if (!controller.running()) return {};
    const auto group = controller.currentGroup();
    return {
        .running = true,
        .registered = controller.registered(),
        .group_available = group.has_value(),
        .in_group = group && group->containsModernIme(),
        .active = controller.query(QStringLiteral("CurrentInputMethod")) == QStringLiteral("modernime"),
    };
}

bool enableInCurrentGroup(bool protectLayout) {
    const Controller controller;
    if (!controller.running() || !controller.registered()) return false;
    auto group = controller.currentGroup();
    if (!group) return false;
    if (group->containsModernIme()) return true;
    group->items.append({QStringLiteral("modernime"), QString{}});
    return controller.saveGroup(*group, protectLayout || gnomeWaylandSession());
}

void reloadEngine() {
    Controller{}.reload();
}

namespace {

bool Group::containsModernIme() const {
    return std::any_of(items.cbegin(), items.cend(), [](const Item &item) {
        return item.first == QStringLiteral("modernime");
    });
}

Controller::Controller() {
    if (!bus_.interface()) return;
    const auto owner = bus_.interface()->serviceOwner(fcitxbus::kService);
    if (owner.isValid()) owner_ = owner.value();
}

bool Controller::running() const { return !owner_.isEmpty(); }

QString Controller::query(const QString &method, const QVariantList &args) const {
    const auto reply = call(method, args);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != QStringLiteral("s")) return {};
    return reply.arguments().first().toString();
}

bool Controller::registered() const {
    return query(QStringLiteral("AddonForIM"), {QStringLiteral("modernime")}) == QStringLiteral("modernime");
}

std::optional<Group> Controller::currentGroup() const {
    const auto name = query(QStringLiteral("CurrentInputMethodGroup"));
    if (name.isEmpty()) return std::nullopt;
    const auto reply = call(QStringLiteral("InputMethodGroupInfo"), {name});
    if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != QStringLiteral("sa(ss)")) return std::nullopt;
    const auto args = reply.arguments();
    const auto layout = args.front().toString();
    const auto items = qdbus_cast<Items>(args.at(1));
    if (layout.isEmpty() || items.isEmpty() ||
        std::any_of(items.cbegin(), items.cend(), [](const Item &item) { return item.first.isEmpty(); })) {
        return std::nullopt;
    }
    return Group{name, layout, items};
}

bool Controller::saveGroup(const Group &group, bool protectLayout) const {
    // Setting the current group triggers a system layout update in Fcitx.
    // Apply the protected setting to that same daemon before modifying the group.
    if (protectLayout && (!preservesInputSources(fcitxWaylandConfig()) ||
        call(QStringLiteral("ReloadAddonConfig"), {QStringLiteral("wayland")}).type() != QDBusMessage::ReplyMessage)) {
        return false;
    }
    qDBusRegisterMetaType<Item>();
    qDBusRegisterMetaType<Items>();
    auto original = group;
    original.items.removeLast();
    if (currentGroup() != original) return false;
    const auto reply = call(QStringLiteral("SetInputMethodGroupInfo"),
                            {group.name, group.layout, QVariant::fromValue(group.items)});
    if (reply.type() != QDBusMessage::ReplyMessage || currentGroup() != group) return false;
    return call(QStringLiteral("Save")).type() == QDBusMessage::ReplyMessage;
}

void Controller::reload() const {
    if (running()) bus_.asyncCall(request(QStringLiteral("ReloadAddonConfig"), {QStringLiteral("modernime")}));
}

QDBusMessage Controller::request(const QString &method, const QVariantList &args) const {
    auto message = fcitxbus::controllerCall(method, owner_);
    message.setArguments(args);
    return message;
}

QDBusMessage Controller::call(const QString &method, const QVariantList &args) const {
    return bus_.call(request(method, args), QDBus::Block, 500);
}

} // namespace
} // namespace modernime
