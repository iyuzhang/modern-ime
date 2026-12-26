#include "service/fcitx_controller.h"

#include "contracts/fcitx_bus.h"
#include "contracts/fcitx_layout.h"
#include "contracts/fcitx_setup.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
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
    QJsonObject preference(const Group &group) const;
    bool select(const QString &owner, const QString &name, const QString &expected,
                const QString &target, bool protectLayout) const;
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
        .preference = group ? controller.preference(*group) : QJsonObject{},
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

bool changeFcitxPreference(const QString &owner, const QString &group, const QString &expected,
                           const QString &target, bool protectLayout) {
    if (owner.isEmpty() || group.isEmpty() || expected.isEmpty() || target.isEmpty()) return false;
    if ((expected == QStringLiteral("modernime")) == (target == QStringLiteral("modernime"))) return false;
    return Controller{}.select(owner, group, expected, target, protectLayout || gnomeWaylandSession());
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
    if (protectLayout && !preservesInputSources(fcitxWaylandConfig())) return false;
    const auto path = protectLayout ? fcitxsetup::kJoinGroupProtected : fcitxsetup::kJoinGroup;
    const auto message = fcitxbus::setupRequest(path, group.name, owner_);
    // Allow the first request to load the engine and dictionaries on demand.
    const auto reply = bus_.call(message, QDBus::Block, 2'500);
    return reply.type() == QDBusMessage::ReplyMessage && currentGroup() == group;
}

QJsonObject Controller::preference(const Group &group) const {
    if (group.items.size() < 3 || !group.containsModernIme()) return {};
    const auto reply = call(QStringLiteral("FullInputMethodGroupInfo"), {group.name});
    if (reply.type() != QDBusMessage::ReplyMessage ||
        reply.signature() != QStringLiteral("sssa{sv}a(sssssssbsa{sv})")) return {};
    const auto args = reply.arguments();
    const auto method = args.at(1).toString();
    if (args.at(0).toString() != group.name || method.isEmpty()) return {};

    // Read the display name from the same Fcitx snapshot as the preferred method.
    const auto entries = args.at(4).value<QDBusArgument>();
    QString label;
    entries.beginArray();
    while (!entries.atEnd()) {
        entries.beginStructure();
        QString id, name;
        entries >> id >> name;
        if (id == method) label = name;
        while (!entries.atEnd()) entries.asVariant();
        entries.endStructure();
    }
    entries.endArray();
    if (label.isEmpty()) return {};
    return {{QStringLiteral("owner"), owner_}, {QStringLiteral("group"), group.name},
            {QStringLiteral("method"), method}, {QStringLiteral("label"), label}};
}

bool Controller::select(const QString &owner, const QString &name, const QString &expected,
                        const QString &target, bool protectLayout) const {
    if (owner != owner_ || (protectLayout && !preservesInputSources(fcitxWaylandConfig()))) return false;
    const auto group = currentGroup();
    if (!group || group->name != name || preference(*group).value(QStringLiteral("method")) != expected) return false;

    const QVariantMap change{{QStringLiteral("Group"), name}, {QStringLiteral("Method"), expected},
                             {QStringLiteral("Target"), target}};
    const auto path = protectLayout ? fcitxsetup::kPreferenceProtected : fcitxsetup::kPreference;
    const auto reply = bus_.call(fcitxbus::setupRequest(path, change, owner_), QDBus::Block, 1'500);
    return reply.type() == QDBusMessage::ReplyMessage && currentGroup() == group &&
           preference(*group).value(QStringLiteral("method")) == target;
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
