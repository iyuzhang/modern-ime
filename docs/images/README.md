# How the screenshots were made

All images here show installed builds of the Modern IME 0.5.0 release candidate. The documents, key sequences and user profiles were created for this demonstration. There is no personal input history, recorded audio or third-party wallpaper in these captures.

## Editor recording

Both GIFs use the [Debian 13 amd64 package from CI #56](https://github.com/iyuzhang/modern-ime/actions/runs/51930590272) at [edfe01a](https://github.com/iyuzhang/modern-ime/commit/edfe01a576b6737945fb33a4043c7b547f670785) in gedit 48.1 with GTK 3, Fcitx 5.1.12 and X11. Each recording starts with the first set of candidates visible so the example also works when autoplay is off.

A test driver sent key events to the editor, checked the loaded plugin, inspected the suggestions and read back both lines. FFmpeg converted each continuous 2560 × 1440 recording to 1280 × 720 at 15 frames per second. The panel and editor text are part of the original recording.

To repeat it, start with a fresh profile. Choose Smart Mix, full Pinyin, Simplified Chinese, automatic spacing, English completion, three candidates, Aurora, horizontal layout and font size 31. In gedit, open a Markdown document with the Cobalt scheme and Noto Sans Mono CJK SC at 40 pt.

| Keys | What to watch |
| --- | --- |
| `anzhuangdocker` | The first suggestion is 安装 Docker. |
| `Space` `Enter` | The first line is committed. The cursor moves to a new line. |
| `dakaigithubkankan` | The first suggestion includes the capitalization and both spaces in 打开 GitHub 看看. |
| `Space` | The complete phrase appears in the editor. |

Both languages use the same sequence. This shortcut recognizes a selection of common names. Dictionaries and learned preferences can change the order of suggestions. To try the second line without starting Fcitx, choose **One Space** in **Overview**.

## Settings windows

The lookup and Appearance PNGs are GNOME 46 window captures from Ubuntu 24.04 on Wayland. For lookup, install the Ubuntu 24.04 amd64 package from CI #56 and select **One Space** before starting Fcitx. The Appearance examples use [7c7abbe](https://github.com/iyuzhang/modern-ime/commit/7c7abbef22b9bc75466924b02605ba40eeaf607d).

For the Appearance screenshots, start Fcitx, open **Appearance** and select **Mint Cat** in the Classic UI preview. Previewing a color scheme leaves the running Fcitx theme unchanged.

## Native candidate window

These are full-screen captures of GNOME Text Editor 46.3 with [22d6e89](https://github.com/iyuzhang/modern-ime/commit/22d6e8960dcd0ca7d17d6116f3a845a9864be357) installed on Ubuntu 24.04, GNOME 46, Wayland. Fcitx 5.1.7 displayed its Classic UI through the IBus frontend. The test desktop used 800 × 600 at 100% scale. The editor used Noto Sans CJK SC 17. The candidate font stayed at Sans 10.

Type `keyi` at the end of a Markdown note and look for 可以. In **Appearance**, preview **Mint Cat**, apply it to Fcitx and confirm. Try the same keys again. Use **Restore colors** to return to the previous scheme. Applications that draw their own candidates may ignore these colors.

| After restoring the default scheme | With Mint Cat applied |
| --- | --- |
| ![White Fcitx candidate window in GNOME Text Editor](native-default.png) | ![The same text with a mint background and cat illustration in the candidate window](native-mint.png) |

See the [project license](../../LICENSE) and the [theme artwork notes](../../assets/themes/README.md).
