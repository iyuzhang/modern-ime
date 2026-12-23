#include "fcitx_context_client.h"

#include <string>

namespace modernime::test {

void FcitxContextClient::checkMixedCommands() {
    const auto expectChineseRun = [&] {
        type("run");
        await([&] {
            return preedit_ == "run" && !candidates_.empty() && candidates_.first().second != "run";
        }, "A command affected unrelated pinyin");
        key(FcitxKey_Escape);
    };

    type("npm run build ");
    expectCommit("npm run build ");
    type("docker run ");
    expectCommit("docker run ");
    type("npm run dev ");
    expectCommit("npm run dev ");
    type("go run ");
    expectCommit("go run ");
    type("docker compose ");
    expectCommit("docker compose ");
    context("Reset");
    type("up ");
    expectCommit("up ");
    expectChineseRun();
    type("npm ");
    expectCommit("npm ");
    key(FcitxKey_BackSpace);
    expectChineseRun();
    type("npm ");
    expectCommit("npm ");
    key(FcitxKey_z, KeyState::Ctrl);
    expectChineseRun();
    type("npm ");
    expectCommit("npm ");
    context("FocusOut");
    context("FocusIn");
    expectChineseRun();
    type("git checkout nihao ");
    expectCommit("git checkout 你好");
    type("git add ");
    expectCommit("git add ");
    require(!key(FcitxKey_period), "Command path became Chinese punctuation");
    key(FcitxKey_space);
    type("npm run");
    expectCommit("npm ");
    await([&] { return !candidates_.empty() && candidates_.first().second == "run"; },
          "No editable subcommand");
    require(key(FcitxKey_space, KeyState::Ctrl_Alt), "Cannot override a command with Chinese");
    await([&] { return !candidates_.empty() && candidates_.first().second != "run"; },
          "The manual Chinese override did not rerank the current word");
    const auto chinese = candidates_.first().second;
    key(FcitxKey_space);
    expectCommit(chinese);
    key(FcitxKey_space, KeyState::Ctrl_Alt);
}

void FcitxContextClient::direct(std::string_view text) {
    for (const auto ch : text) {
        if (key(ch)) throw std::runtime_error("Unexpected conversion while typing " + std::string(text));
    }
}

void FcitxContextClient::checkClientReset() {
    const auto interrupt = [&] {
        context("SetSurroundingText", {"中 ", 2u, 2u});
        type("helloW");
        expectCommit("helloW");
        context("SetSurroundingText", {"中 helloW", 8u, 8u});
        require(!key(FcitxKey_o), "Camel case did not enter passthrough");
        context("Reset");
    };
    const auto expectFresh = [&] {
        require(key(FcitxKey_n), "A reset leaked code passthrough into new text");
        key(FcitxKey_Escape);
    };
    interrupt();
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    QThread::msleep(900);
    direct("rld ");
    expectFresh();
    interrupt();
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    require(!key(FcitxKey_BackSpace), "Direct input swallowed Backspace");
    context("Reset");
    context("SetSurroundingText", {"中 helloW", 8u, 8u});
    direct("orld ");
    interrupt();
    context("SetSurroundingText", {"中 helloWo", 9u, 8u});
    expectFresh();
    interrupt();
    context("SetSurroundingText", {"helloWo", 7u, 7u});
    expectFresh();
    interrupt();
    context("SetSurroundingText", {"中 hellowo", 9u, 9u});
    expectFresh();
    interrupt();
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    context("SetSurroundingText", {"中 helloXo", 9u, 9u});
    expectFresh();
    interrupt();
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    context("SetSurroundingTextPosition", {7u, 7u});
    expectFresh();
    interrupt();
    key(FcitxKey_BackSpace);
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    expectFresh();
    interrupt();
    context("FocusOut");
    context("FocusIn");
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    expectFresh();
    for (const auto privacy : {CapabilityFlag::Sensitive, CapabilityFlag::Password}) {
        interrupt();
        capabilities(privacy);
        capabilities();
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        expectFresh();
    }
    interrupt();
    capabilities(CapabilityFlag::NoFlag, false);
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    expectFresh();
    capabilities();
    for (const auto move : {FcitxKey_Home, FcitxKey_End, FcitxKey_Left, FcitxKey_Right, FcitxKey_Delete}) {
        interrupt();
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        require(!key(move), "A direct input token intercepted navigation or deletion");
        expectFresh();
    }
    interrupt();
    QThread::msleep(600);
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    expectFresh();
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkBatchedClientEdits() {
    type("https:");
    expectCommit("https:");
    context("SetSurroundingText", {"https:", 6u, 6u});
    direct("//example.or");
    context("SetSurroundingText", {"https://example.or", 18u, 18u});
    direct("g/docs?");
    context("Reset");
    context("SetSurroundingText", {"https://example.org/docs?", 25u, 25u});
    direct("q=1&b=a%20b ");
    const auto delayedSlash = [&](bool acknowledged) {
        context("SetSurroundingText", {"", 0u, 0u});
        type("https:");
        expectCommit("https:");
        if (acknowledged) context("SetSurroundingText", {"https:", 6u, 6u});
        direct("/");
        context("Reset");
    };
    const auto expectFresh = [&] {
        require(key(FcitxKey_n), "An unrelated client update turned normal text into a URL");
        key(FcitxKey_Escape);
    };
    delayedSlash(false);
    context("SetSurroundingText", {"https:", 6u, 6u});
    direct("/");
    context("Reset");
    context("SetSurroundingText", {"https://", 8u, 8u});
    direct("example.org?q=1 ");
    delayedSlash(true);
    context("SetSurroundingText", {"https:", 6u, 6u});
    expectFresh();
    delayedSlash(false);
    context("SetSurroundingText", {"https:/", 6u, 6u});
    expectFresh();
    delayedSlash(false);
    context("SetSurroundingText", {"https:", 6u, 6u});
    context("SetSurroundingText", {"httpS:", 6u, 6u});
    expectFresh();
    context("SetSurroundingText", {"可以使用", 4u, 4u});
    type("std:");
    expectCommit(" std:");
    capabilities(CapabilityFlag::NoFlag, false);
    context("SetSurroundingText", {"可以使用std", 7u, 7u});
    capabilities();
    direct(":");
    context("Reset");
    context("SetSurroundingText", {"可以使用 std:", 9u, 9u});
    direct("vector ");
    context("SetSurroundingText", {"可以使用", 4u, 4u});
    type("std:");
    expectCommit(" std:");
    capabilities(CapabilityFlag::NoFlag, false);
    direct(":");
    context("Reset");
    context("SetSurroundingText", {"可以使用 std::", 10u, 10u});
    capabilities();
    direct("vector ");
    context("SetSurroundingText", {"", 0u, 0u});
    type("hello@");
    expectCommit("hello@");
    capabilities(CapabilityFlag::NoFlag, false);
    context("SetSurroundingText", {"hello", 5u, 5u});
    capabilities();
    direct("e");
    context("Reset");
    context("SetSurroundingText", {"hello@e", 7u, 7u});
    direct("xampl");
    require(!key(FcitxKey_BackSpace) && !key(FcitxKey_BackSpace), "Batched corrections were swallowed");
    context("Reset");
    context("SetSurroundingText", {"hello@exam", 10u, 10u});
    direct("ple.org ");
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkSplitAcknowledgements() {
    const auto report = [&](const QString &text) {
        const auto offset = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, offset, offset});
    };
    const auto delayed = [&](const QString &first) {
        report("中 ");
        type("helloW");
        expectCommit("helloW");
        capabilities(CapabilityFlag::NoFlag, false);
        report("中 hello");
        capabilities();
        direct("o");
        context("Reset");
        report(first);
        context("Reset");
    };
    const auto expectFresh = [&] {
        require(key(FcitxKey_n), "An unrelated second reset retained literal mode");
        key(FcitxKey_Escape);
    };
    delayed("中 helloW");
    report("中 helloWo");
    direct("rld ");
    for (const auto &first : {"中 hello", "中 hellow", "中 helloWo", "中 helloW "}) {
        delayed(first);
        report("中 helloWo");
        expectFresh();
    }
    delayed("中 helloW");
    report("中 helloW");
    expectFresh();
    delayed("中 helloW");
    context("FocusOut");
    context("FocusIn");
    report("中 helloWo");
    expectFresh();
    delayed("中 helloW");
    context("SetSurroundingText", {"中 helloWo", 9u, 8u});
    expectFresh();
    report("");
}

void FcitxContextClient::checkLineBoundaries() {
    for (const bool currentLineOnly : {true, false}) {
        context("SetSurroundingText", {"你好\n", 3u, 3u});
        type("helloW");
        expectCommit("helloW");
        capabilities(CapabilityFlag::NoFlag, false);
        const auto prefix = currentLineOnly ? QString{} : QStringLiteral("你好\n");
        const auto offset = static_cast<uint>(prefix.size());
        context("SetSurroundingText", {prefix + "helloW", offset + 6u, offset + 6u});
        capabilities();
        direct("o");
        context("Reset");
        context("SetSurroundingText", {prefix + "helloWo", offset + 7u, offset + 7u});
        direct("rld ");
    }
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkLongClientText() {
    for (const auto bytes : {16383, 16384, 16385, 50 * 1024, 250 * 1024, 1024 * 1024}) {
        const auto count = (bytes - 8) / 3;
        const auto prefix = QStringLiteral("文").repeated(count) + QString(bytes - 7 - 3 * count, ' ');
        const auto setText = [&](const QString &value) {
            const auto offset = static_cast<uint>(prefix.size() + value.size());
            context("SetSurroundingText", {prefix + value, offset, offset});
        };
        setText("");
        type("helloW");
        expectCommit("helloW");
        setText("helloW");
        direct("o");
        context("Reset");
        setText("helloWo");
        direct("r");
        context("Reset");
        setText("helloWor");
        direct("ld ");
    }
    const auto insertBeforeTail = [&] {
        context("SetSurroundingText", {"🙂中後", 2u, 2u});
        type("helloW");
        expectCommit(" helloW");
        context("SetSurroundingText", {"🙂中 helloW後", 9u, 9u});
        direct("o");
        context("Reset");
    };
    insertBeforeTail();
    context("SetSurroundingText", {"🙂中 helloWo後", 10u, 10u});
    direct("rld ");
    for (const auto edited : {"abcHelloWo後", "🙂中 helloWo"}) {
        insertBeforeTail();
        context("SetSurroundingText", {edited, 10u, 10u});
        require(key(FcitxKey_n), "An edited UTF-8 prefix or tail reused an old byte offset");
        key(FcitxKey_Escape);
    }
    const auto oversized = QStringLiteral("文").repeated(350000) + ' ';
    context("SetSurroundingText", {oversized, 350001u, 350001u});
    type("helloW");
    expectCommit("helloW");
    direct("o");
    context("Reset");
    context("SetSurroundingText", {oversized + "helloWo", 350008u, 350008u});
    require(key(FcitxKey_n), "A client reset exceeded the UTF-8 scan limit");
    key(FcitxKey_Escape);
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkPathsAndUrls() {
    context("Reset");
    direct("./build/app ");
    direct("../src/main.cpp ");
    direct("~/src/app ");
    direct("--output=tmp ");
    for (const bool surrounding : {true, false}) {
        capabilities(CapabilityFlag::NoFlag, surrounding);
        for (const auto separator : {FcitxKey_space, FcitxKey_Return, FcitxKey_KP_Enter}) {
            context("SetSurroundingText", {"", 0u, 0u});
            type("nihao ");
            expectCommit("你好");
            require(!key(separator), "A word boundary was not passed through");
            direct("./src/main.cpp ");
            type("nihao ");
            expectCommit("你好");
            require(key(FcitxKey_period), "A period after Chinese started a file path");
            expectCommit("。");
        }
        const auto chinese = [&] {
            context("Reset");
            context("SetSurroundingText", {"", 0u, 0u});
            type("nihao ");
            expectCommit("你好");
        };
        if (surrounding) {
            chinese();
            context("SetSurroundingText", {"你好", 2u, 0u});
            direct("./src/main.cpp ");
        }
        for (const auto command : {FcitxKey_a, FcitxKey_x, FcitxKey_z, FcitxKey_BackSpace}) {
            chinese();
            require(!key(command, KeyState::Ctrl), "The input method intercepted an editor shortcut");
            require(!key(FcitxKey_period), qPrintable(QString("Previous sentence persisted after Ctrl+%1, surrounding=%2")
                                                        .arg(static_cast<int>(command)).arg(surrounding)));
            direct("/src/main.cpp ");
        }
        for (const auto deletion : {FcitxKey_BackSpace, FcitxKey_Delete}) {
            chinese();
            key(FcitxKey_a, KeyState::Ctrl);
            require(!key(deletion), "The input method swallowed a selection deletion");
            direct("../src/main.cpp ");
        }
        chinese();
        key(FcitxKey_Home);
        direct("~/src/main.cpp ");
        chinese();
        key(FcitxKey_BackSpace);
        key(FcitxKey_BackSpace);
        direct("./main.cpp ");
        chinese();
        key(FcitxKey_BackSpace);
        key(FcitxKey_period);
        expectCommit("。");
        chinese();
        key(FcitxKey_s, KeyState::Ctrl);
        key(FcitxKey_period);
        expectCommit("。");
    }
    capabilities();
    context("SetSurroundingText", {"git commit ", 11u, 11u});
    direct("-");
    context("Reset");
    context("SetSurroundingText", {"git commit -", 12u, 12u});
    direct("m ");
    context("SetSurroundingText", {"", 0u, 0u});
    type("https:");
    expectCommit("https:");
    direct("//example.org?q=1&x=a%20b#docs ");
    type("helloW");
    expectCommit("helloW");
    direct("orld?");
    type("nihao ");
    expectCommit("你好");
    key(FcitxKey_period);
    expectCommit("。");
}

} // namespace modernime::test
