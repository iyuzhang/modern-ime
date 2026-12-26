#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    if (argc != 2) return 1;
    QQuickView view;
    auto *engine = view.engine();
    const auto settings = engine->evaluate(QStringLiteral("({formatHotkey: key => key})"));
    view.rootContext()->setContextProperty(QStringLiteral("settings"), QVariant::fromValue(settings));
    QVariantMap config{{"input_mode", "auto"}, {"pinyin_scheme", "full_pinyin"}, {"enable_english_completion", true},
                       {"insert_spacing", true}, {"commit_raw_hotkey", "Ctrl+Enter"}};
    view.setInitialProperties({{"inputActive", true}, {"editorHeight", 120}, {"dictationHint", ""}, {"config", config}});
    view.setSource(QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1])));
    auto *practice = view.rootObject();
    if (!practice) return 2;
    auto *editor = practice->findChild<QQuickItem *>(QStringLiteral("typingPractice"));
    if (!editor) return 3;

    const auto guide = [&] { return practice->property("guidance").toString(); };
    const auto step = [&] { return practice->property("mixedStep").toInt(); };
    const auto done = [&] { return practice->property("matched").toBool(); };
    const auto preedit = [&](const QString &text) {
        QInputMethodEvent event(text, {});
        QCoreApplication::sendEvent(editor, &event);
    };
    editor->setProperty("text", QStringLiteral("你好"));
    if (!done()) return 4;
    practice->setProperty("selected", 1);
    if (done() || !guide().contains("key")) return 5;
    const auto first = guide();
    preedit(QStringLiteral("key"));
    if (guide() == first || !guide().contains("i")) return 6;
    const auto extend = guide();
    preedit(QStringLiteral("keyi"));
    if (guide() == extend || !guide().contains(QStringLiteral("可以"))) return 7;
    preedit(QString{});
    editor->setProperty("text", QStringLiteral("你好可以用"));
    if (step() != 2 || !guide().contains("apt")) return 8;
    const auto automatic = guide();
    config["insert_spacing"] = false;
    practice->setProperty("config", config);
    if (guide() == automatic) return 9;
    editor->setProperty("text", QStringLiteral("你好可以用 apt "));
    if (step() != 3 || !guide().contains("insta")) return 10;
    const auto completion = guide();
    config["enable_english_completion"] = false;
    practice->setProperty("config", config);
    if (guide() == completion || !guide().contains("install")) return 11;
    editor->setProperty("text", QStringLiteral("你好可以用 apt install "));
    if (step() != 4 || !guide().contains("Ctrl+Enter")) return 12;
    editor->setProperty("text", QStringLiteral("你好可以用 apt install git"));
    if (!done() || step() != 5) return 13;
    editor->setProperty("text", QStringLiteral("你好可以用 apt install gi"));
    if (done() || step() != 4) return 14;
    editor->setProperty("text", QString{});
    if (step() || done() || guide() != first) return 15;
    config["insert_spacing"] = true;
    config["enable_english_completion"] = true;
    practice->setProperty("config", config);
    practice->setProperty("selected", 2);
    if (!guide().contains("dakaigithubkankan") || !guide().contains("打开 GitHub 看看")) return 16;
    editor->setProperty("text", QStringLiteral("打开 GitHub 看看"));
    if (!done()) return 17;
    config["insert_spacing"] = false;
    config["traditional_chinese"] = true;
    practice->setProperty("config", config);
    if (done() || !guide().contains("打開GitHub看看")) return 18;
    editor->setProperty("text", QStringLiteral("打開GitHub看看"));
    if (!done()) return 19;
    config["enable_english_completion"] = false;
    practice->setProperty("config", config);
    if (done() || guide().contains("dakaigithubkankan")) return 20;
    return 0;
}
