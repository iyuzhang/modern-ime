#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QTimer>

#include <iostream>

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QQuickView view;
    QQmlComponent component(view.engine());
    component.setData(R"qml(
        import QtQuick 2.15
        import QtQuick.Window 2.15
        Rectangle {
            id: root
            width: 480
            height: 120
            color: "white"
            property alias enteredText: editor.text
            property string returnEvents: ""
            property int forwardedSlashShortcuts: 0
            TextInput {
                id: editor
                anchors.fill: parent
                anchors.margins: 20
                focus: true
                onTextChanged: {
                    if (Window.window) Window.window.title = "Modern IME Fcitx smoke " + text.length
                }
                font.pixelSize: 28
                color: "black"
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Slash && event.modifiers === Qt.ControlModifier) {
                        root.forwardedSlashShortcuts += 1
                        event.accepted = true
                    }
                }
                Keys.onReturnPressed: function(event) {
                    root.returnEvents += "RETURN_PRESS=" + editor.text + "\n"
                    event.accepted = true
                }
                Keys.onReleased: function(event) {
                    if (event.key === Qt.Key_F12) {
                        event.accepted = true
                        Qt.quit()
                    }
                    if (event.key === Qt.Key_Return) {
                        root.returnEvents += "RETURN_RELEASE=" + editor.text + "\n"
                    }
                }
            }
        }
    )qml", QUrl(QStringLiteral("qrc:/modern-ime-fcitx-smoke.qml")));
    auto *root = component.create();
    if (!root) {
        std::cerr << "could not create the Qt input client\n";
        return 2;
    }
    view.setContent(QUrl(), &component, root);
    view.setTitle(QStringLiteral("Modern IME Fcitx smoke"));
    view.show();
    QObject::connect(view.engine(), &QQmlEngine::quit, &app, [&] {
        std::cout << "RESULT=" << root->property("enteredText").toString().toStdString() << '\n';
        std::cout << root->property("returnEvents").toString().toStdString();
        std::cout << "SLASH_SHORTCUT_COUNT=" << root->property("forwardedSlashShortcuts").toInt() << '\n';
        app.quit();
    });
    QTimer::singleShot(45'000, &app, [] {
        std::cerr << "Timed out waiting for the end of the keyboard sequence\n";
        QCoreApplication::exit(3);
    });
    return app.exec();
}
