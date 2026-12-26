# Modern IME

[简体中文](README.md) · [Compatibility](docs/status.md#english) · [Build instructions](docs/development.md) · [Privacy](PRIVACY.md#data-and-privacy)

**Type Chinese, English and code in the same Linux text field.** Modern IME is a Fcitx 5 input method with full Pinyin, seven Shuangpin layouts, English completion and optional local Mandarin dictation.

Type `key` and the first suggestion is the English word. Add `i` and 可以 moves to the front. Keep typing to finish `可以用 apt install git` (“You can use apt install git”) without switching modes.

![Typing key, adding i to get 可以, then completing an apt command in gedit](docs/images/editor-en.gif)

[Keystrokes and recording setup](docs/images/README.md) · [Still image](docs/images/lookup-en.png)

## Try the 0.5.0 release candidate

This page shows `0.5.0-rc1`, currently in testing. The [published 0.4.0 release](https://github.com/iyuzhang/modern-ime/releases/tag/v0.4.0) has a different interface and feature set. Its package is for Ubuntu 24.04 amd64 only.

| Distribution | Candidate builds |
| --- | --- |
| Ubuntu 24.04, Ubuntu 26.04 and Debian 13 | Separate amd64 and arm64 packages for each release |
| Fedora | [Build an RPM locally](packaging/fedora/README.md). The default recipe omits the downloaders. |
| Arch Linux x86_64 | [Build for your account](docs/arch.md#per-user-installation). On GNOME, check the sign-in notes before installing dependencies. |
| Other Linux systems | [Build and install from source](docs/development.md) |

- **Public download.** If `v0.5.0-rc1` is listed under [Releases](https://github.com/iyuzhang/modern-ime/releases), you can download it without signing in. Use `dpkg --print-architecture` to check your CPU architecture. Save the matching `.deb` and `SHA256SUMS` from that release in an empty folder without renaming either file.
- **Development preview.** If this version is not listed yet, sign in to GitHub and use the CI link in the [preview notes for #2](https://github.com/iyuzhang/modern-ime/pull/2). Download `release-assets` and extract it into an empty folder. It includes all six packages and the checksum file. If the preview has expired, you can [build from source](docs/development.md).

Run this from the directory containing `SHA256SUMS`. It selects the package for the current OS release and CPU and stops if the matching checksum is missing, ambiguous or incorrect. Check the build source too. The first installation may need a network connection to fetch system packages.

```bash
(
  set -eu
  . /etc/os-release
  file="modern-ime-0.5.0-rc1-$ID-$VERSION_ID-$(dpkg --print-architecture).deb"
  test -f "$file" || { printf 'Missing %s\n' "$file" >&2; exit 1; }
  line=$(awk -v f="$file" '$2 == f { print; n++ } END { exit n != 1 }' SHA256SUMS) || {
    printf 'Expected one checksum for %s\n' "$file" >&2
    exit 1
  }
  printf '%s\n' "$line" | sha256sum --check --strict -
  sudo apt install "./$file"
)
```

### Start typing

1. Open **Modern IME** from the applications menu, or run `modern-ime-settings`. Before setup, choose **Add i** to see the suggestions change. Use `Ctrl+F` to look up your own Pinyin. The preview leaves your personal dictionary untouched. The practice area learns by default. To opt out before typing, switch off **Dictionary → Learn as I type**.
2. Follow **Overview** to start Fcitx 5. On GNOME Wayland with multiple input sources, [review the change](docs/status.md#english) before choosing **Keep sources and start**. On Plasma Wayland, select Fcitx 5 in **System Settings → Virtual Keyboard**.
3. Choose **Enable and try**. Type `nihao` and press Space to get 你好. If already enabled, press `Alt+T` in **Overview** to focus the practice area. Select **Mixed** to type the line from the recording with step-by-step hints.
4. Open an editor and choose Modern IME from the Fcitx menu. If the Fcitx shortcut (often `Ctrl+Space`) activates a different input method, choose **Make default** in **Overview**.

If you need to start Fcitx 5 manually after each login, open **Diagnostics → Use Fcitx 5 at sign-in**. On GNOME Wayland, use [Add startup entry](docs/status.md#english) if offered. You can leave Language Support unchanged.

## Things to try

These examples use Smart Mix with full Pinyin and a fresh dictionary.

| Result | Keys |
| --- | --- |
| `git status` | `git` → Space → `status` → Enter. Enter commits the literal text without adding a trailing space. |
| `install` | Type `insta` and press the number shown next to `install`. |
| `fcitx5`, `qt6` | Type the name including the digit. The panel shows when digits belong to the text. |
| 鑫 | Type `ujinjinjin` to look up a character by its three 金 components. |
| `` `v12` `` | Type both backticks to keep `v12` literal in Markdown. |
| 7 | Type `v(1+2*3)` and press Space. |

For names like `x86` and `foo2`, choose **Input → Number keys → Type digits**. To select a candidate by number, move the highlight with an arrow key first. For literal `v8` or `v2`, turn off **Date, time and special input** too. This also disables the calculator and component lookup shown above.

When leaving a text field, Modern IME asks the app to cancel unfinished input. Press Space to select a candidate or Enter to keep the literal text before switching. You can change this in **Input**.

Keyboard conversion works offline. **Dictionary** lets you add names, phrases and English words. You can clear learned entries at any time. [See what is kept](PRIVACY.md#data-and-privacy).

**Dictation** is optional. Download or import a [local model](docs/voice.md) and select a microphone. Finish any Pinyin composition first. Hold `F8`, wait for the listening prompt and speak. Release to insert the text or press `Esc` before releasing to cancel. By default you can resume typing Pinyin immediately. Selected words follow the transcript in the same field. Without a selected microphone, `F8` remains available to your applications.

To check names and numbers first, turn off **Insert automatically** in **Dictation**. Use `Page Down` and `Page Up` to read long results. Press `Enter` on any page to insert the entire transcript or `Esc` to discard it. Switching fields discards unconfirmed text. **Hold to talk** and **Press to toggle** remember this setting separately.

**Appearance** offers 16 themes. X11 uses the custom panel by default. Wayland uses the native Fcitx panel. **Prefer horizontal** requests a vertical list for very long rows to keep the first candidate in view. The desktop may choose its own layout.

You can preview a Classic UI color scheme before applying it. A confirmed change affects every input method using that panel and can be undone. [Compare the two color schemes in GNOME Text Editor](docs/images/README.md#native-candidate-window).

![Previewing Mint Cat with horizontal candidates in the Appearance tab on GNOME Wayland](docs/images/appearance-en.png)

## Help improve Modern IME

A short, reproducible sequence of keystrokes is especially useful. [Report a typing issue](CONTRIBUTING.md#contributing), [report a security concern privately](SECURITY.md#report-privately) or see the [changelog](CHANGELOG.md).

Maintained by [iyuzhang](https://github.com/iyuzhang) · [MIT license](LICENSE) · [Third-party notices](THIRD_PARTY.md)
