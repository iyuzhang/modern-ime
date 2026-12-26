# Modern IME

[English](README.en.md) · [使用手册](docs/usage.md) · [兼容性](docs/status.md) · [开发与打包](docs/development.md) · [隐私说明](PRIVACY.md)

**给 Linux 上经常在中文、命令和代码之间切换的人。** Modern IME 是一款 Fcitx 5 输入法，支持全拼、七种双拼、英文补全和可选的本地普通话听写。

连续敲 `dakaigithubkankan`，按一次空格，得到「打开 GitHub 看看」。输入法会补好大小写和词间空格。

![在 gedit 中连打 anzhuangdocker 和 dakaigithubkankan，各按一次空格写出“安装 Docker”和“打开 GitHub 看看”](docs/images/editor-zh.gif)

[9 秒实录的按键与环境](docs/images/README.md) · [查看静态预览](docs/images/lookup-zh.png)

## 试用 0.5.0 候选版

**Ubuntu 24.04、Ubuntu 26.04、Debian 13** 均有 `amd64` 和 `arm64` 安装包。

1. [打开试用页，下载候选版](https://github.com/iyuzhang/modern-ime/pull/2)。登录 GitHub 后点「直接下载试用包」，解压到空目录。六个安装包中只需安装一个。
2. 在解压目录打开终端，运行下面的命令。它会根据系统版本和处理器架构选择安装包，校验通过后才会请求安装。首次安装可能需要联网获取依赖。

<details>
<summary><strong>展开安装命令</strong> · 自动选择并校验 .deb</summary>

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

若提示文件缺失或校验失败，请核对下载来源和系统版本。不要混用不同系统的安装包。

</details>

[公开发行页](https://github.com/iyuzhang/modern-ime/releases)列出 `v0.5.0-rc1` 后，可免登录下载对应的 `.deb` 和同版 `SHA256SUMS`，保留原文件名，按上面的步骤安装。[0.4.0](https://github.com/iyuzhang/modern-ime/releases/tag/v0.4.0) 仅提供 Ubuntu 24.04 amd64 包，功能与本页不同。预览链接过期时可[从源码构建](docs/development.md)。

### 打出第一行字

GNOME Wayland 有多个输入源时，请先了解[保留输入源的影响](docs/usage.md#登录时使用-fcitx-5)。看到启动提示后，可选「保留输入源并启动」。KDE Plasma Wayland 则在系统设置的「虚拟键盘」中选择 Fcitx 5。

1. 从应用菜单打开 **Modern 输入法**（英文名 **Modern IME**）。还没启用时，先点「连打词组」看候选，或按 `Ctrl+F` 查自己的词。预览不写入个人词库。实际试打默认开启学习，试打前可在「词库 → 自动学习」关闭。
2. 按概览提示启动 Fcitx 5，选「启用并试打」。输入 `nihao`，按空格，得到「你好」。已启用时，在概览按 `Alt+T` 可直接试打。点「连打词组」，跟着提示写出「打开 GitHub 看看」。
3. 切回编辑器，在 Fcitx 菜单选中 Modern 输入法。如果切换键（通常是 `Ctrl+Space`）仍会启用另一个输入法，可以回到概览点「设为首选」。

如果每次登录都要手动启动 Fcitx 5，打开「诊断 → [登录时使用 Fcitx 5](docs/usage.md#登录时使用-fcitx-5)」。在 GNOME Wayland 看到「添加启动项…」时，可直接在此设置，无需再改「语言支持」。

## 适合放在手边的几个例子

| 想输入 | 在默认智能混合、全拼下试试 |
| --- | --- |
| 安装 Docker | `anzhuangdocker` → 空格。连打支持部分常用英文名，其他词可分段输入。 |
| 可以用 apt install git | 点「中英混输」。输入 `key` 时首选是英文，再加 `i` 就变成「可以」。跟着提示完成命令。 |
| `git status` | `git` → 空格 → `status` → 回车。回车原样提交，不补尾空格。 |
| `install` | 输入 `insta`，按 `install` 旁的编号。 |
| `fcitx5`、`qt6` | 直接输入。面板提示「数字直输」时，数字会跟着词走。 |
| `` `v12` `` | 两侧反引号也一起输入，代码里的 `v12` 保持原样。 |
| 鑫 | 输入 `ujinjinjin`，三个「金」组成「鑫」。 |
| 7 | 输入 `v(1+2*3)`，按空格。 |

常写 `x86`、`foo2` 这类名称，可以在「输入 → 数字键用途」选择「优先输入数字」。要按编号选词，先用方向键移动高亮。还想直接输入 `v8`、`v2`，可关闭「日期 / 时间与 v / u 特殊模式」，上面的算式和拆字快捷输入也会随之关闭。

候选会随词库和学习记录调整。常用人名、短语和英文可以在「词库」中添加。键盘输入离线可用。可以随时清除学习记录。[查看保留内容](PRIVACY.md)。

**听写**　按需安装或导入[本地模型](docs/voice.md)，选好麦克风。按住 `F8`，看到「聆听中」后说话，默认松开提交，松开前按 `Esc` 取消。也可以[先校对再提交](docs/voice.md#先校对再提交)。不使用听写时无需模型或麦克风。

**外观**　X11 默认使用自绘窗，Wayland 默认使用 Fcitx 原生面板。可以先预览 16 套主题。将配色应用到 Fcitx 经典界面会影响共用它的其他输入法，确认后才会更改，也能还原。[对比文本编辑器中应用和还原配色的效果](docs/usage.md#候选窗与配色)。

![GNOME Wayland 上的外观设置，预览薄荷猫咪配色和横向候选](docs/images/appearance-zh.png)

## 一起改进

一段能重现的按键顺序最有用。欢迎[反馈输入体验](CONTRIBUTING.md)、[私下报告安全问题](SECURITY.md)或查看[更新记录](CHANGELOG.md)。

由 [iyuzhang](https://github.com/iyuzhang) 维护 · [MIT](LICENSE) · [第三方许可与素材来源](THIRD_PARTY.md)
