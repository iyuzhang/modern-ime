# Modern IME

**A modern Fcitx5 Chinese input method for Ubuntu / Linux: smart Chinese-English mixing, Full Pinyin & Shuangpin, offline dictation, and modern themes out of the box.**

Type `git status` or `std::vector` and it commits verbatim with ASCII punctuation; keep typing `nihao,shijie.` and Chinese candidates with full-width punctuation appear automatically. Hold `F8` to dictate offline and release to commit punctuated text.

**Ubuntu 24.04 x86_64** · Verified on **KDE Plasma 5.27 / X11** · Automatic native panel fallback on **Wayland**

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [**Download .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.2.1/modern-ime_0.2.1_amd64.deb) · [Release notes and checksum](https://github.com/iyuzhang/modern-ime/releases/tag/v0.2.1) · [Usage guide (Chinese)](docs/usage.md) · [简体中文](README.md)

![Screen recording: git status is committed as typed, then nihaoshijie opens Chinese candidates and Space commits 你好世界.](docs/images/mixed-input.gif)

*Mix shell commands and Chinese pinyin in the same input box without manual switching.*

## Highlights

| Area | Capabilities |
| --- | --- |
| **Smart Mixed Input & Punctuation** | Auto-detects commands, paths, and code tokens with per-app preference learning, without truncating pinyin prefixes (`key` / `keyi`). Outputs Chinese punctuation & paired quotes in prose while keeping decimals (`3.14`), code (`std::vector`), and terminals ASCII. |
| **Full Pinyin, Shuangpin & Fuzzy** | Full Pinyin plus **7 built-in Shuangpin schemes** (Xiaohe, Ziranma, MS, Ziguang, ABC, Zhongwenzhixing, PinyinJiajia); built-in typo correction (`gn/ng`, `ue/ve`) and 14 configurable fuzzy pinyin pairs. |
| **Dynamic Learning & Extra Dicts** | Learns into dynamic user dictionary and bigram history so new words join full-sentence decoding; auto-loads CJK Ext-B and extra `.dict`/`.txt` dictionaries placed in `~/.local/share/modern-ime/dicts/` (compatible with Fcitx5 pinyin dictionaries). |
| **Fast Editing & Quick Input** | Segmented preedit with cursor editing, bracket character selection (`[` / `]`), one-key candidate forgetting, Simplified/Traditional toggle, optional next-word prediction, `rq`/`sj`/`xq` date/time, pinyin emoji, and `v`-mode numbers/currency/math (`v(12+8)*3`). |
| **Offline Voice & Modern UI** | Local streaming dictation (`F8` push-to-talk, punctuation restored on release, audio kept strictly in memory); **12 candidate themes** (including animated mascots) with mouse support and HiDPI scaling, plus automatic native Fcitx5 panel fallback on Wayland. |

![Modern IME appearance settings showing 12 themes and candidate previews](docs/images/appearance.png)

## Everyday Shortcuts

| Action | Default Key |
| --- | --- |
| Tap to toggle Chinese / English · Temporary Chinese | Single-tap `Shift` · `Ctrl+Alt+Space` |
| Toggle Chinese / ASCII punctuation · Simplified / Traditional | `Ctrl+.` · `Ctrl+Shift+F` |
| Page candidates · Pick first / last character of candidate | `-` `=` (`PgUp`/`PgDn`) · `[` `]` |
| Move preedit cursor / delete segment | `Ctrl+←/→`, `Home`/`End`, `Delete` · `Ctrl+BackSpace` |
| Forget / block unwanted candidate | `Ctrl+Delete` or `Ctrl+Shift+1–9` |
| Offline push-to-talk · Commit raw · Cancel | `F8` · `Enter` · `Esc` |

## Install

See the [compatibility notes](docs/status.md) for other environments.

1. Download `modern-ime_0.2.1_amd64.deb` and `SHA256SUMS` from [v0.2.1](https://github.com/iyuzhang/modern-ime/releases/tag/v0.2.1).
2. Install with:

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.2.1_amd64.deb
   ```

3. Open **Modern IME** from the application menu, click **启用 Modern IME** (Enable Modern IME), and select it in Fcitx. Settings are currently in Simplified Chinese.

## Development & Docs

[Build from source](docs/development.md) · [Usage guide](docs/usage.md) · [Architecture](docs/architecture.md) · [Compatibility](docs/status.md) · [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)
