# Modern IME

**A genuinely modern Fcitx5 Chinese input method for Ubuntu / Linux — layered glass themes with spring pop-out motion, an anti-pollution personal lexicon with BackSpace regret-undo, zero-truncation Chinese-English mixing, Full Pinyin & Shuangpin, one-click open-source dictionaries, and offline voice dictation.**

Type `git status`, `llm`, or `std::vector` and literal tokens rank first (structural code tokens pass straight through, while pure-lowercase words never truncate mid-word) with ASCII punctuation; keep typing `nihao,shijie.` or `3个` / `1.一些说明` and Chinese sentences with full-width punctuation flow naturally. Backspace an accidental commit immediately and Modern IME cancels its learning with zero lexicon pollution. Hold `F8` to dictate offline and release to commit punctuated text.

**Ubuntu 24.04 x86_64** · Verified on **KDE Plasma 5.27 / X11** · Automatic native panel fallback on **Wayland**

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [**Download .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.3.0/modern-ime_0.3.0_amd64.deb) · [Release notes and checksum](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0) · [Usage guide (Chinese)](docs/usage.md) · [简体中文](README.md)

![Modern IME 16 layered glass themes showcase: Cyber Neon, Mint Cat, Sunset Glow, Obsidian Gold, Crystal Sky, and Berry Bear](docs/images/themes-showcase.png)

*Live-rendered candidate windows showcasing layered glass gradients, full-color emojis, interactive mascots, offline tech completion, `v`-mode math, and `u`-mode chaizi decomposition.*

![Live recording of spring pop-out candidate motion, gliding neon selection pill, color emojis, and mascot bounce](docs/images/candidate-motion.gif)

*Staggered spring pop-out entrance, liquid gliding selection capsule, full-color emoji rendering, and reactive typing mascot (configurable between Pop / Soft / Off in Settings).*

## Highlights

| Area | Capabilities |
| --- | --- |
| **16 Glass Themes & Spring Motion** | **4 flagship aurora themes** (Cyber Neon, Sunset Glow, Obsidian Gold, Crystal Sky), **4 original interactive mascots** (Mint Cat, Berry Bear, Moon Rabbit, Starlight that hop as you type), and **8 classic light/dark themes**; `OutBack` spring pop-out animations, liquid gliding selection pill, automatic color emoji font fallback, mouse-wheel paging, right-click forget, and HiDPI scaling. |
| **Anti-Pollution Personal Lexicon** | Ends "one typo hijacks #1 forever": a **1.5s deferred commit buffer** silently cancels learning when you immediately BackSpace a mistake; typo-free pinyin validation blocks misspelled/truncated keys while honoring fuzzy pinyin, Shuangpin, and initial jianpin; single picks enter slot #2 probation, 2nd pick promotes to #1, multi-segment phrases get a 72h fresh boost, plus 30-day half-life decay and competitive demotion. |
| **Smart Mixed Input & Completion** | Structural code tokens (uppercase/CamelCase, digits, operators, paths) auto-passthrough and cleanly exit passthrough on full BackSpace; standalone digits and `/` or `-` after Chinese no longer trap English mode; pure-lowercase developer & English words rank first without mid-word truncation (`ll`/`llm`, `tr`/`true`, `key`/`keyi`). Built-in offline tech prefix completion and smart Chinese/ASCII punctuation. |
| **Full Pinyin, Shuangpin & Dicts** | Full Pinyin plus **7 built-in Shuangpin schemes**, 14 fuzzy pinyin pairs, and common/advanced typo correction; **one-click SHA-256 verified community dictionary packs** (`zhwiki`, `web-slang`, `moegirl`) with zero-restart hot reload, plus custom `.dict`/`.txt` loading and JSON backup export/import. |
| **Fast Editing, Chaizi & Macros** | Syllable-level cursor editing, **`Tab` single-character filter**, bracket character picking (`[`/`]`), one-key or right-click candidate forgetting, Simplified/Traditional toggle, optional next-word prediction, `rq`/`sj`/`xq` date/time, full-color pinyin emojis (preserving top 3 single-char homophones), `v`-mode math/currency, full-pinyin `u`-mode (chaizi with tone pinyin, `ux` Unicode hex, symbols), and `{date}`/`{time}` macros. |
| **Offline Voice & Dark Settings UI** | Local streaming dictation (`F8` push-to-talk, punctuation restored on release, audio kept strictly in memory, promoted-only ASR hotwords); modern dark settings app with live pop-out preview, promoted vs. probation lexicon badges, and structured diagnostics. |

![Modern IME dark appearance settings showing live pop-out candidate preview and 16 layered glass themes](docs/images/appearance.png)

## Everyday Shortcuts

| Action | Default Key |
| --- | --- |
| Tap to toggle Chinese / English · Temporary Chinese | Single-tap `Shift` · `Ctrl+Alt+Space` |
| Toggle Chinese / ASCII punctuation · Simplified / Traditional | `Ctrl+.` · `Ctrl+Shift+F` |
| Page candidates · Pick first / last char · Single-char filter | `-` `=` (or wheel, `PgUp`/`PgDn`) · `[` `]` · `Tab` |
| Move preedit cursor by syllable / delete syllable | `Ctrl+←/→`, `Home`/`End`, `Delete` · `Ctrl+BackSpace` |
| Forget / block unwanted candidate | `Ctrl+Delete`, `Ctrl+Shift+1–9`, or right-click candidate |
| Offline push-to-talk · Commit raw · Cancel | `F8` / `Enter` / `Esc` |

## Install

See the [compatibility notes](docs/status.md) for other environments.

1. Download the `.deb` package and `SHA256SUMS` from [Releases](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0) (or build the latest package directly from `main` via [Build from source](docs/development.md)).
2. Install with:

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.3.0_amd64.deb
   ```

3. Open **Modern IME** from the application menu, click **启用 Modern IME** (Enable Modern IME), and select it in Fcitx. Settings are currently in Simplified Chinese.

## Development & Docs

[Build from source](docs/development.md) · [Usage guide](docs/usage.md) · [Architecture](docs/architecture.md) · [Compatibility](docs/status.md) · [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)
