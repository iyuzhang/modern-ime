#include "fcitx_context_client.h"

#include <string>

namespace modernime::test {

void FcitxContextClient::checkAssignments() {
    const auto saved = config_;
    config_.learn_from_input = false;
    configure();
    for (const auto *name : {"x", "k", "name", "mode", "key"}) {
        context("Reset");
        type(name);
        key(FcitxKey_equal);
        expectSingleCommit(QString::fromLatin1(name) + "=");
        direct("nihao ");
    }
    const auto page = [&](std::string_view input) {
        type(input);
        require(key(FcitxKey_equal), "Paging key was sent to the editor");
        await([&] { return !preedit_.isEmpty() && pageHasPrevious_; }, "Assignment swallowed a page change");
        require(key(FcitxKey_minus), "Cannot page back after an equals sign");
        await([&] { return !pageHasPrevious_; }, "Minus did not return to the first page");
        key(FcitxKey_Escape);
    };
    page("nihao");
    page("zhongwen");
    page("pinyin");
    page("nh");

    config_.input_mode = InputMode::Chinese;
    configure();
    page("x");
    page("name");
    config_.input_mode = InputMode::Auto;
    config_.next_page_hotkey = "equal";
    configure();
    page("x");
    config_.next_page_hotkey = saved.next_page_hotkey;
    config_.minus_equal_page = false;
    configure();
    type("myvariable=");
    expectSingleCommit("myvariable=");
    direct("beijing ");
    config_ = saved;
    configure();
}

void FcitxContextClient::checkMixedCommands() {
    const auto expectChineseRun = [&] {
        type("run");
        await([&] {
            return preedit_ == "run" && !candidates_.empty() && candidates_.first().second != "run";
        }, "A command affected unrelated pinyin");
        key(FcitxKey_Escape);
    };

    type("run");
    await([&] { return preedit_ == "run" && !candidates_.empty() && candidates_.first().second != "run"; },
          "Missing standalone Chinese reading for run");
    const auto reading = candidates_.first().second;
    key(FcitxKey_space);
    expectSingleCommit(reading);
    context("SetSurroundingText", {"", 0u, 0u});
    type("go run ");
    expectCommit("go run ");
    expectChineseRun();
    type("uv run ");
    expectCommit("uv run ");
    type("flatpak run ");
    expectCommit("flatpak run ");
    type("go mod tidy ");
    expectCommit("go mod tidy ");
    type("fcitx5");
    expectSingleCommit("fcitx5");
    direct(" ");
    type("ftp:");
    expectSingleCommit("ftp:");
    direct("//example.org/a?b=1 ");
    type("mailto:");
    expectSingleCommit("mailto:");
    direct("foo@example.org ");
    type("flatpak run org.");
    expectCommit("flatpak run org.");
    direct("gnome.TextEditor ");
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
        if (key(ch)) {
            throw std::runtime_error("Unexpected conversion at [" + std::string(1, ch) + "] while typing " +
                                     std::string(text));
        }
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

void FcitxContextClient::checkPathsAndUrls() {
    context("Reset");
    direct("./build/app ");
    direct("../src/main.cpp ");
    direct("~/src/app ");
    direct("--output=tmp ");
    for (const bool surrounding : {true, false}) {
        capabilities(CapabilityFlag::NoFlag, surrounding);
        for (const auto name : {"src", "etc", "docs", "assets", "tests", "lib", "usr", "bin", "qt", "py", "pictures"}) {
            context("Reset");
            context("SetSurroundingText", {"", 0u, 0u});
            type(name);
            require(key(FcitxKey_slash), "A relative directory did not consume the slash");
            const auto path = QString::fromLatin1(name) + "/";
            expectSingleCommit(path);
            const auto end = static_cast<uint>(path.size());
            context("SetSurroundingText", {path, end, end});
            direct("main.cpp ");
        }
    }
    capabilities();
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("shi/");
    expectSingleCommit("是/");
    context("Reset");
    type("src");
    await([&] { return candidates_.size() >= 2; }, "Missing alternatives for src");
    const auto second = candidates_[1].second;
    key(FcitxKey_Right);
    key(FcitxKey_slash);
    expectSingleCommit(second + "/");
    for (const auto ch : {'/', '.'}) {
        context("Reset");
        type("insta");
        await([&] { return candidates_.size() >= 2 && candidates_[1].second == "install"; },
              "Missing an English completion for insta");
        key(FcitxKey_Right);
        key(ch);
        const auto completed = QString("install") + QChar::fromLatin1(ch);
        expectSingleCommit(completed);
        const auto end = static_cast<uint>(completed.size());
        context("SetSurroundingText", {completed, end, end});
        direct("sh ");
        context("SetSurroundingText", {"", 0u, 0u});
    }

    for (const bool surrounding : {true, false}) {
        capabilities(CapabilityFlag::NoFlag, surrounding);
        for (const auto separator : {FcitxKey_space, FcitxKey_Return, FcitxKey_KP_Enter}) {
            context("SetSurroundingText", {"", 0u, 0u});
            type("nihao ");
            expectCommit("你好");
            if (surrounding && separator == FcitxKey_space) {
                require(key(separator), "A queued separator used a different channel from the word");
                expectSingleCommit(" ");
            } else {
                require(!key(separator), "A word boundary was not passed through");
            }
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
