# Modern IME

**Chinese pinyin, shell commands, and offline dictation in one Fcitx5 input method.**

Type `git status` as usual, then start a Chinese phrase in pinyin. Modern IME brings up candidates as you type. For dictation, hold `F8` and release to commit the transcript with punctuation.

**Ubuntu 24.04 x86_64** · Tested on **KDE Plasma 5.27 / X11**

[**Download .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.1.8/modern-ime_0.1.8_amd64.deb) · [Release notes and checksum](https://github.com/iyuzhang/modern-ime/releases/tag/v0.1.8) · [Usage guide (Chinese)](docs/usage.md) · [简体中文](README.md)

**Switch between Chinese and English automatically.** In the default mixed mode, common commands, paths, and recognizable code pass through as typed, while ordinary pinyin opens Chinese candidates. For ambiguous input, choose a Chinese candidate or press `Enter` to submit the original text.

![Screen recording: git status is committed as typed, then nihaoshijie opens Chinese candidates and Space commits 你好世界.](docs/images/mixed-input.gif)

## Install

See the [compatibility notes](docs/status.md) for other environments.

Download `modern-ime_0.1.8_amd64.deb` and `SHA256SUMS` from [v0.1.8](https://github.com/iyuzhang/modern-ime/releases/tag/v0.1.8), then run:

```bash
sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.1.8_amd64.deb
```

Open **Modern IME** from the application menu and click **启用 Modern IME** (Enable Modern IME). Select it in Fcitx, type `nihao`, and press Space to commit 你好. Settings are currently in Simplified Chinese.

## How it works in everyday use

- **Mix Chinese and code.** Common commands and code pass through as typed. Press `Enter` during composition to commit the original text, or press `Ctrl+Alt+Space` to temporarily prefer Chinese.
- **Compose long phrases.** Pick candidates with the keyboard or mouse. Completed phrases can be learned in a local dictionary with import and export.
- **Dictate offline.** In the **语音** (Voice) settings, download the optional model and select your microphone. Recognition runs on your machine and audio stays in memory.

[Build from source](docs/development.md) · [Architecture](docs/architecture.md) · [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)
