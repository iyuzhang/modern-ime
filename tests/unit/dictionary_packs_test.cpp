#include "language-core/dictionary_files.h"
#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"

#include <catch2/catch_test_macros.hpp>
#include <libime/pinyin/pinyindictionary.h>

#include <QTemporaryDir>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

void writeDictionary(const fs::path &file) {
    libime::PinyinDictionary dictionary;
    constexpr auto user = libime::PinyinDictionary::UserDict;
    std::istringstream words("词条测试 ci'tiao'ce'shi 0.0\n");
    dictionary.load(user, words, libime::PinyinDictFormat::Text);
    dictionary.save(user, file.c_str(), libime::PinyinDictFormat::Binary);
}

} // namespace

TEST_CASE("dictionaryFiles_onlyGroupsKnownBinaryNamesAndDatedReleases") {
    QTemporaryDir temporary;
    REQUIRE(temporary.isValid());
    const auto root = fs::path(temporary.path().toStdString());
    const auto pack = [&](const std::string &name) {
        CAPTURE(name);
        const auto path = root / name;
        std::ofstream(path) << "fixture";
        const auto files = modernime::dictionaryFiles(root);
        REQUIRE(files.size() == 1);
        fs::remove(path);
        return files.front().pack;
    };
    CHECK(pack("zhwiki.dict") == "zhwiki");
    CHECK(pack("zhwiki-20261018.dict") == "zhwiki");
    CHECK(pack("web-slang.dict") == "web-slang");
    CHECK(pack("web-slang-20261018.dict") == "web-slang");
    CHECK(pack("moegirl.dict") == "moegirl");
    for (const auto *name : {"zhwikisource.dict", "zhwiki.txt", "zhwiki-1234567.dict", "zhwiki-2026test.dict",
                             "custom-20261018.dict", "my-web-slang.dict", "web-slang-20261018-alt.dict"}) {
        CHECK(pack(name).empty());
    }
}

TEST_CASE("reloadExtraDictionaries_prefersOneWorkingCopyOfEachSharedPack") {
    QTemporaryDir temporary;
    REQUIRE(temporary.isValid());
    const auto root = fs::path(temporary.path().toStdString());
    const auto local = root / "user";
    const auto shared = root / "system";
    fs::create_directories(local);
    fs::create_directories(shared);
    writeDictionary(shared / "zhwiki.dict");
    writeDictionary(shared / "web-slang.dict");
    writeDictionary(shared / "zhwikisource.dict");
    writeDictionary(local / "zhwiki-20200101.dict");
    writeDictionary(local / "zhwiki-20261018.dict");
    writeDictionary(local / "zhwiki-custom.dict");
    writeDictionary(local / "web-slang-20261018.dict");
    modernime::LanguageCore core(":memory:", "/usr/share/libime/sc.dict", {local, shared});

    const auto loaded = [&](const std::string &name) {
        return std::ranges::count(core.loadedDictionaries(), name);
    };
    REQUIRE(loaded("zhwiki-20261018.dict") == 1);
    CHECK(loaded("zhwiki-20200101.dict") == 0);
    CHECK(loaded("zhwiki.dict") == 0);
    CHECK(loaded("web-slang-20261018.dict") == 1);
    CHECK(loaded("web-slang.dict") == 0);
    CHECK(loaded("zhwikisource.dict") == 1);
    CHECK(loaded("zhwiki-custom.dict") == 1);

    std::ofstream(local / "zhwiki-20261018.dict") << "invalid\n";
    fs::remove(local / "web-slang-20261018.dict");
    core.reloadExtraDictionaries();
    CHECK(loaded("zhwiki-20261018.dict") == 0);
    CHECK(loaded("zhwiki-20200101.dict") == 1);
    CHECK(loaded("zhwiki.dict") == 0);
    CHECK(loaded("web-slang.dict") == 1);

    fs::remove(local / "zhwiki-20200101.dict");
    core.reloadExtraDictionaries();
    CHECK(loaded("zhwiki.dict") == 1);
    CHECK(fs::exists(shared / "zhwiki.dict"));
}

TEST_CASE("Supplemental terms participate in normal Pinyin decoding and survive pack reloads") {
    modernime::LanguageCore core(":memory:");
    const auto first = [&](std::string_view raw) {
        CAPTURE(raw);
        const auto result = core.candidates(raw, 9);
        REQUIRE_FALSE(result.empty());
        REQUIRE(result.front().consumed_input == raw.size());
        return result.front().text;
    };

    CHECK(first("banxiaoshi") == "半小时");
    CHECK(first("san'dian'ban") == "三点半");
    CHECK(first("kuaidigui") == "快递柜");
    CHECK(first("yuyihuabanben") == "语义化版本");
    CHECK(first("duizhanyichu") == "堆栈溢出");
    // An exact dictionary match must not take over an unrelated longer sentence.
    CHECK(first("yidianbanfa") == "一点办法");
    CHECK(first("anzhuangbaojingqi") == "安装报警器");
    CHECK(first("xianshifuwuqi") == "显示服务器");
    core.reloadExtraDictionaries();
    CHECK(first("banxiaoshihoutixingwo") == "半小时后提醒我");
    CHECK(first("sandianbankaihui") == "三点半开会");

    REQUIRE(core.lexicon().upsert({.reading = "sandianban", .output = "三点版", .pinned = true}));
    REQUIRE(core.lexicon().blockEntry("kuaidigui", "快递柜"));
    core.refreshUserLexicon();
    CHECK(first("sandianban") == "三点版");
    const auto candidates = core.candidates("kuaidigui", 30);
    CHECK(std::ranges::none_of(candidates, [](const auto &item) { return item.text == "快递柜"; }));
}
