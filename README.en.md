# Modern IME

**Type Chinese and code without constantly switching modes.** A Chinese input method for Fcitx5 on Linux with full Pinyin, Shuangpin and offline dictation.

[**Download for Ubuntu 24.04 (amd64)**](https://github.com/iyuzhang/modern-ime/releases/download/v0.4.0/modern-ime_0.4.0_amd64.deb) · [Checksum and release notes](https://github.com/iyuzhang/modern-ime/releases/tag/v0.4.0) · [Usage guide in Chinese](docs/usage.md) · [简体中文](README.md)

![Typing git status, 可以使用 std::vector and Chinese punctuation in one Qt text field, with keystrokes shown below](docs/images/mixed-input.gif)

*Recorded in smart mode on Ubuntu 24.04 using X11 (Xvfb). Watch the second line. Adding `i` to `key` brings up 可以 (“can”).*

## Try these in one text field

| To write | What to type |
| --- | --- |
| `git status` | Type `git`, press Space, type `status`, then press Enter to commit it as typed. |
| `key` or 可以 | After `key`, press Enter for the English word or keep typing `i` to see candidates for `keyi`. |
| 可以使用 `std::vector` | Select the Chinese words, then type the code. Both colons stay ASCII. |
| `3.14` and 中文，英文。 | The decimal point stays ASCII. After selecting Chinese words, `,` and `.` produce Chinese punctuation. |

**Picked the wrong word?** Press Backspace immediately, within 1.5 seconds, to cancel learning from that selection. Picking a word once won't put it first next time.

**Hold `F8` to dictate.** Download the model once from the 语音 (Voice) settings page. After that, recognition runs offline. Release the key to insert punctuated text or press `Esc` before releasing to cancel.

## Install and enable

This is an early preview tested on Ubuntu 24.04 x86_64 with KDE Plasma 5.27 and X11. Wayland uses the native Fcitx5 candidate panel, so it looks different from the recording. See the [compatibility notes](docs/status.md) for other environments.

1. Download `modern-ime_0.4.0_amd64.deb` and `SHA256SUMS` from [v0.4.0](https://github.com/iyuzhang/modern-ime/releases/tag/v0.4.0) into the same directory.
2. In that directory, verify the package before installing it.

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.4.0_amd64.deb
   ```

3. Open **Modern IME** from the application menu, click **启用 Modern IME** (Enable Modern IME), then select it in Fcitx5. Settings are currently in Simplified Chinese.

[Build and upgrade](docs/development.md) · [Usage and troubleshooting](docs/usage.md) (in Chinese)

## Choose a candidate window

On X11, preview 16 themes in Settings. Choose a spring animation, a gentle fade or no animation.

![Six candidate window themes showing technical completions, character lookup and arithmetic](docs/images/themes-showcase.png)

<details>
<summary>Watch the animations and preview the appearance settings</summary>

![Candidate entry, selection highlight and mascot animations](docs/images/candidate-motion.gif)

![Theme picker and live preview](docs/images/appearance.png)

</details>

<details>
<summary>More input options and keyboard shortcuts</summary>

- Use full Pinyin or one of seven Shuangpin layouts, with fuzzy matching, typo correction and simplified or traditional output.
- Install optional dictionaries for Chinese Wikipedia, web slang and Moegirlpedia. Technical terms in English have offline completion.
- In full Pinyin, type `ujinjinjin` to find 鑫 by its components or `ux4e2d` for 中. Use `v` for arithmetic, or `rq`, `sj` and `xq` for the date, time and day of the week.

| Action | Default shortcut |
| --- | --- |
| Toggle Chinese and English / temporarily prefer Chinese | Tap `Shift` / `Ctrl+Alt+Space` |
| Toggle punctuation style / simplified and traditional Chinese | `Ctrl+.` / `Ctrl+Shift+F` |
| Change pages / prioritize single characters | `-`, `=` or the mouse wheel / `Tab` |
| Move by syllable / delete a syllable | `Ctrl+←`, `Ctrl+→` / `Ctrl+Backspace` |
| Forget the highlighted candidate / forget by number | `Ctrl+Delete` / `Ctrl+Shift+1–9` |

</details>

## Further testing and feedback

If the input method guesses the wrong language, please [open an issue](https://github.com/iyuzhang/modern-ime/issues) with the application, input mode, anonymized keystrokes, expected text and actual output. Feedback on multiple displays, scaling changes and Wayland is especially useful.

If Modern IME makes typing Chinese on Linux easier for you, consider starring the project.

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [Architecture](docs/architecture.md) · [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)
