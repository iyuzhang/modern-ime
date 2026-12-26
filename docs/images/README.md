# How the screenshots were made

All images here show installed builds of the Modern IME 0.5.0 release candidate. The documents, key sequences and user profiles were created for this demonstration. There is no personal input history, recorded audio or third-party wallpaper in these captures.

## Editor recording

Both GIFs show the [Debian 13 amd64 package from CI #54](https://github.com/iyuzhang/modern-ime/actions/runs/51904017508) at [76b64d7](https://github.com/iyuzhang/modern-ime/commit/76b64d744225193a0b9ecfcaa3c561c27dae9a0d) in gedit 48.1 with GTK 3, Fcitx 5.1.12 and X11. Recording starts with `key` already typed so the suggestions are visible when autoplay is off. The next key is `i`.

A test driver sent ordinary key events to the editor, checked the loaded plugin and candidate counts, then read back the completed document. FFmpeg converted each continuous 2560 × 1440 recording to 1280 × 720 at 15 frames per second. We checked the visible suggestions in both GIFs. There are no overlays or simulated suggestions.

To repeat it, choose Smart Mix, full Pinyin, Simplified Chinese, automatic spacing, English completion, five candidates, Aurora, horizontal layout and font size 31. In gedit, open a Markdown document with the Cobalt scheme and Noto Sans Mono CJK SC at 40 pt. Put the cursor after two spaces on an empty line. Start with a fresh profile.

| Keys | What to watch |
| --- | --- |
| `key` | The first suggestion is `key`. |
| `i` | The composition is now `keyi`. 可以 moves to the first position. |
| `Space` `yong` `Space` | The editor receives 可以用. |
| `apt` `Space` `insta` | `install` appears next to the literal prefix. |
| `2` `Space` `git` `Enter` | The completed line reads `可以用 apt install git`. |

The English and Chinese takes use the same sequence. Dictionaries and learned preferences may change the order of suggestions.

## Settings windows

The lookup and Appearance PNGs are GNOME 46 window captures from Ubuntu 24.04 on Wayland. Both use [7c7abbe](https://github.com/iyuzhang/modern-ime/commit/7c7abbef22b9bc75466924b02605ba40eeaf607d) with the default GNOME login configuration. Launch Modern IME before starting Fcitx and select **Add i** in the lookup preview.

For the Appearance screenshots, start Fcitx, open **Appearance** and select **Mint Cat** in the Classic UI preview. Previewing a color scheme leaves the running Fcitx theme unchanged.

## Native candidate window

These are full-screen captures of GNOME Text Editor 46.3 with [22d6e89](https://github.com/iyuzhang/modern-ime/commit/22d6e8960dcd0ca7d17d6116f3a845a9864be357) installed on Ubuntu 24.04, GNOME 46, Wayland. Fcitx 5.1.7 displayed its Classic UI through the IBus frontend. The test desktop used 800 × 600 at 100% scale. The editor used Noto Sans CJK SC 17. The candidate font stayed at Sans 10.

Type `keyi` at the end of a Markdown note and look for 可以. In **Appearance**, preview **Mint Cat**, apply it to Fcitx and confirm. Try the same keys again. Use **Restore colors** to return to the previous scheme. Applications that draw their own candidates may ignore these colors.

| After restoring the default scheme | With Mint Cat applied |
| --- | --- |
| ![White Fcitx candidate window in GNOME Text Editor](native-default.png) | ![The same text with a mint background and cat illustration in the candidate window](native-mint.png) |

See the [project license](../../LICENSE) and the [theme artwork notes](../../assets/themes/README.md).
