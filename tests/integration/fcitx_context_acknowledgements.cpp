#include "fcitx_context_client.h"

#include <string>

namespace modernime::test {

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
    for (const auto &firstSlash : {QStringLiteral("https:/"), QStringLiteral("https:x")}) {
        delayedSlash(false);
        context("SetSurroundingText", {"https:", 6u, 6u});
        direct("/");
        context("Reset");
        context("SetSurroundingText", {firstSlash, 7u, 7u});
        if (!firstSlash.endsWith('/')) {
            expectFresh();
            continue;
        }
        direct("e");
        context("Reset");
        context("SetSurroundingText", {"https://", 8u, 8u});
        direct("xample.org?q=1 ");
    }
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
    const auto delayed = [&](const QString &first, std::string_view keys = "o") {
        report("中 ");
        type("helloW");
        expectCommit("helloW");
        capabilities(CapabilityFlag::NoFlag, false);
        report("中 hello");
        capabilities();
        direct(keys);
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
    delayed("中 helloW", "or");
    report("中 helloWo");
    direct("ld ");
    for (const auto &changed : {"中 helloW", "中 helloWx", "尾 helloWo"}) {
        delayed("中 helloW", "or");
        report(changed);
        expectFresh();
    }
    delayed("中 helloX", "or");
    report("中 helloWo");
    expectFresh();
    delayed("中 helloW", "orl");
    report("中 helloWo");
    expectFresh();
    for (const auto &first : {"中 hello", "中 hellow", "中 helloWo", "中 helloW "}) {
        delayed(first);
        report("中 helloWo");
        expectFresh();
    }
    for (const auto &changed : {"中 helloWx", "中 otherXo", "中 helloXo"}) {
        delayed("中 helloW");
        report(changed);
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

void FcitxContextClient::checkOverlappingDirectKeys() {
    const auto report = [&](const QString &text) {
        const auto offset = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, offset, offset});
    };
    const auto acknowledge = [&](const QString &text) {
        context("Reset");
        report(text);
    };
    const auto start = [&] {
        report("");
        type("helloW");
        expectSingleCommit("helloW");
    };
    const auto expectFresh = [&] {
        require(key(FcitxKey_n), "A repeated, missing or regressed update retained a direct token");
        key(FcitxKey_Escape);
    };
    start();
    direct("xz");
    report("helloWxz");
    key(FcitxKey_BackSpace);
    report("helloWx");
    key(FcitxKey_BackSpace);
    report("helloW");
    direct("or");
    acknowledge("helloWo");
    direct("ld ");
    for (const auto &changed : {"helloWx", "otherXo", "helloXo"}) {
        start();
        report("helloW");
        direct("or");
        acknowledge(changed);
        expectFresh();
    }
    start();
    report("hell");
    direct("o");
    acknowledge("helloW");
    direct("r");
    acknowledge("helloWo");
    direct("l");
    acknowledge("helloWor");
    direct("d ");
    start();
    acknowledge("helloW");
    direct("o");
    acknowledge("helloWo");
    direct("rl");
    acknowledge("helloWor");
    acknowledge("helloWorl");
    direct("d ");
    start();
    report("helloW");
    direct("or");
    acknowledge("helloWo");
    direct("l");
    acknowledge("helloWo");
    expectFresh();
    start();
    report("helloW");
    direct("orl");
    acknowledge("helloWo");
    expectFresh();
    start();
    report("helloW");
    direct("or");
    report("helloWo");
    acknowledge("helloWo");
    expectFresh();
    start();
    report("helloW");
    direct("or");
    require(!key(FcitxKey_BackSpace), "A pending direct edit swallowed a deletion");
    acknowledge("helloW");
    expectFresh();
    report("");
}

void FcitxContextClient::checkSplitCaretUpdates() {
    const auto start = [&] {
        context("SetSurroundingText", {"中 ", 2u, 2u});
        type("helloW");
        expectCommit("helloW");
        context("SetSurroundingText", {"中 hello", 7u, 7u});
        direct("o");
        context("Reset");
        context("SetSurroundingText", {"中 helloW", 8u, 8u});
    };
    const auto expectFresh = [&] {
        require(key(FcitxKey_n), "An unrelated edit was taken for a delayed caret update");
        key(FcitxKey_Escape);
    };
    start();
    context("SetSurroundingText", {"中 helloWo", 8u, 8u});
    direct("r");
    context("Reset");
    context("SetSurroundingTextPosition", {9u, 9u});
    direct("ld ");
    start();
    context("SetSurroundingText", {"中 helloWo", 8u, 8u});
    context("SetSurroundingTextPosition", {9u, 9u});
    direct("rld ");
    start();
    context("SetSurroundingText", {"中 helloWo", 8u, 8u});
    context("Reset");
    context("SetSurroundingTextPosition", {9u, 9u});
    direct("rld ");
    start();
    context("SetSurroundingText", {"中 helloWo", 9u, 9u});
    direct("rld ");
    for (const auto &changed : {"中 helloW", "中 helloWn", "中 helloWo ", "中 hellowo", "中 helloXo"}) {
        start();
        context("SetSurroundingText", {changed, 8u, 8u});
        expectFresh();
    }
    start();
    context("SetSurroundingText", {"中 helloWo", 8u, 8u});
    context("SetSurroundingTextPosition", {8u, 9u});
    expectFresh();
    start();
    context("SetSurroundingText", {"中 helloWo", 8u, 8u});
    context("SetSurroundingTextPosition", {7u, 7u});
    expectFresh();
    start();
    context("SetSurroundingText", {"中 helloWo", 8u, 8u});
    require(!key(FcitxKey_Left), "A pending caret location intercepted navigation");
    expectFresh();
    context("SetSurroundingText", {"", 0u, 0u});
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

} // namespace modernime::test
