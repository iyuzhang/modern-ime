# How the screenshots were made

All images here show the installed Modern IME 0.5.0 release candidate at [3c2c47d](https://github.com/iyuzhang/modern-ime/commit/3c2c47ddc2ad15ec77254d4751aa33dc0e086a68). The documents, key sequences and user profiles were created for this demonstration. There is no personal input history, recorded audio or third-party wallpaper in these captures.

## Editor recording

The two GIFs show a continuous capture of gedit 48.1 on Debian 13 with the GTK 3 frontend, Fcitx 5.1.12, X11 and the packaged plugin. A test driver sent ordinary key events to the editor. The run checked the loaded plugin, the displayed candidate lists and the final saved text. FFmpeg converted the full 2560 × 1440 recording to 1280 × 720 at 15 frames per second. The timing is unchanged. There are no added overlays or simulated suggestions.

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

The PNGs are window captures from Ubuntu 24.04, GNOME 46 on Wayland. Launch Modern IME before starting Fcitx and select **Add i** in the lookup preview. For the second view, start Fcitx, open **Appearance** and select **Mint Cat** in the Classic UI preview. Previewing a color scheme leaves the running Fcitx theme unchanged.

See the [project license](../../LICENSE) and the [theme artwork notes](../../assets/themes/README.md).
