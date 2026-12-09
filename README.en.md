# Modern IME

**A modern Fcitx5 Chinese input method for Ubuntu / Linux: smart Chinese-English mixing, Full Pinyin & Shuangpin, one-click open-source dictionaries, offline dictation, and modern themes out of the box.**

Type `git status`, `llm`, or `std::vector` and literal tokens rank first (structural code tokens pass straight through, while pure-lowercase words never truncate mid-word) with ASCII punctuation; keep typing `nihao,shijie.` and Chinese sentences with full-width punctuation appear automatically. Hold `F8` to dictate offline and release to commit punctuated text.

**Ubuntu 24.04 x86_64** · Verified on **KDE Plasma 5.27 / X11** · Automatic native panel fallback on **Wayland**

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [**Download .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.3.0/modern-ime_0.3.0_amd64.deb) · [Release notes and checksum](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0) · [Usage guide (Chinese)](docs/usage.md) · [简体中文](README.md)

![Screen recording: git status is committed as typed, then nihaoshijie opens Chinese candidates and Space commits 你好世界.](docs/images/mixed-input.gif)

*Mix shell commands and Chinese pinyin in the same input box without manual switching.*

## Highlights

| Area | Capabilities |
| --- | --- |
| **Smart Mixed Input & Completion** | Structural code tokens (uppercase/CamelCase, digits, operators, paths) auto-passthrough; pure-lowercase developer & learned English words rank first without mid-word truncation (`ll`/`llm`, `tr`/`true`, `key`/`keyi`). Built-in offline English/tech prefix completion (case-preserving) and context-aware Chinese/ASCII punctuation. |
| **Full Pinyin, Shuangpin & Typo Fix** | Full Pinyin plus **7 built-in Shuangpin schemes** (Xiaohe, Ziranma, MS, Ziguang, ABC, Zhongwenzhixing, PinyinJiajia); built-in common and advanced typo correction (`gn/ng`, `ue/ve`, transpositions) and 14 configurable fuzzy pinyin pairs. |
| **Dynamic Learning & Extra Dicts** | Learns into dynamic user dictionary and bigram history so new words join full-sentence decoding; **one-click SHA-256 verified community dictionary packs** (`zhwiki`, `web-slang`, `moegirl`) with zero-restart hot reload, plus custom `.dict`/`.txt` loading and backup export/import. |
| **Fast Editing, Chaizi & Macros** | Syllable-level cursor editing, **`Tab` single-character filter**, bracket character picking (`[`/`]`), one-key or right-click candidate forgetting, Simplified/Traditional toggle, optional next-word prediction, `rq`/`sj`/`xq` date/time, pinyin emoji, `v`-mode math/currency, full-pinyin `u`-mode (chaizi with tone pinyin, `ux` Unicode hex, symbols), and `{date}`/`{time}` dynamic phrase macros. |
| **Offline Voice & Dark Settings UI** | Local streaming dictation (`F8` push-to-talk, punctuation restored on release, audio kept strictly in memory); **12 candidate themes** (mouse wheel paging, right-click forget, HiDPI, automatic native Fcitx5 panel fallback on Wayland) and a redesigned dark settings app with live preview and structured diagnostics. |

![Modern IME redesigned dark appearance settings showing live candidate preview and 12 themes](docs/images/appearance.png)

## Everyday Shortcuts

| Action | Default Key |
| --- | --- |
| Tap to toggle Chinese / English · Temporary Chinese | Single-tap `Shift` · `Ctrl+Alt+Space` |
| Toggle Chinese / ASCII punctuation · Simplified / Traditional | `Ctrl+.` · `Ctrl+Shift+F` |
| Page candidates · Pick first / last char · Single-char filter | `-` `=` (or wheel, `PgUp`/`PgDn`) · `[` `]` · `Tab` |
| Move preedit cursor by syllable / delete syllable | `Ctrl+←/→`, `Home`/`End`, `Delete` · `Ctrl+BackSpace` |
| Forget / block unwanted candidate | `Ctrl+Delete`, `Ctrl+Shift+1–9`, or right-click candidate |
| Offline push-to-talk · Commit raw · Cancel | `F8` · `Enter` · `Esc` |

## Install

See the [compatibility notes](docs/status.md) for other environments.

1. Download `modern-ime_0.3.0_amd64.deb` and `SHA256SUMS` from [v0.3.0](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0).
2. Install with:

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.3.0_amd64.deb
   ```

3. Open **Modern IME** from the application menu, click **启用 Modern IME** (Enable Modern IME), and select it in Fcitx. Settings are currently in Simplified Chinese.

## Development & Docs

[Build from source](docs/development.md) · [Usage guide](docs/usage.md) · [Architecture](docs/architecture.md) · [Compatibility](docs/status.md) · [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)
