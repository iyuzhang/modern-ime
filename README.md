# Modern IME

**写代码，打中文，不必反复切换。** 一款基于 Fcitx5 的 Linux 中文输入法，支持全拼、双拼和离线听写。

[**下载 Ubuntu 24.04 安装包（amd64）**](https://github.com/iyuzhang/modern-ime/releases/download/v0.4.0/modern-ime_0.4.0_amd64.deb) · [校验文件和版本说明](https://github.com/iyuzhang/modern-ime/releases/tag/v0.4.0) · [使用手册](docs/usage.md) · [English](README.en.md)

![同一个 Qt 文本框内连续输入 git status、可以使用 std::vector 和中文标点，底部显示按键序列](docs/images/mixed-input.gif)

*实录 · Ubuntu 24.04 / X11（Xvfb）· 智能混输模式。注意第二行，从 `key` 继续敲 `i`，就能选到「可以」。*

## 在同一个输入框里试试

| 你想写 | 怎么输入 |
| --- | --- |
| `git status` | 敲 `git` 后按空格，再敲 `status`，按回车原样提交。 |
| `key` 或「可以」 | 敲完 `key` 仍可编辑。按回车保留英文，继续敲 `i` 则按 `keyi` 选词。 |
| 可以使用 `std::vector` | 中文选词后直接输入代码，两个冒号保持半角。 |
| `3.14` 和「中文，英文。」 | 小数点保持半角，中文选词后输入 `,` 和 `.` 得到中文标点。 |

**选错词可以反悔。** 上屏后 1.5 秒内立即按退格，输入法会取消这次学习。偶尔选一次的词不会马上挤到首位。

**想用语音时，按住 `F8`。** 首次在设置的「语音」页联网下载模型。之后可离线听写，松开提交带标点的文字，松开前按 `Esc` 取消。

## 安装与启用

当前为早期预览版。在 Ubuntu 24.04 x86_64、KDE Plasma 5.27、X11 上验证过。Wayland 使用 Fcitx5 原生候选面板，外观与录屏不同。其他桌面和应用的验证范围见[兼容性记录](docs/status.md)。

1. 从 [v0.4.0](https://github.com/iyuzhang/modern-ime/releases/tag/v0.4.0) 下载 `modern-ime_0.4.0_amd64.deb` 和 `SHA256SUMS`，放到同一目录。
2. 在该目录执行以下命令，校验通过后才会安装。

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.4.0_amd64.deb
   ```

3. 从应用菜单打开 **Modern 输入法**，点击 **启用 Modern IME**，然后在 Fcitx5 中选中它。

[从源码构建与升级](docs/development.md) · [常见问题与使用手册](docs/usage.md)

## 选一套喜欢的候选窗

X11 下有 16 套主题。设置页可实时预览，动效可选灵动弹出、轻柔渐显或关闭。

![六种候选窗实机效果，包含技术词补全、拆字和算式](docs/images/themes-showcase.png)

<details>
<summary>查看候选窗动效与外观设置</summary>

![候选词弹出、方向键移动高亮和角色动效](docs/images/candidate-motion.gif)

![外观页的主题选择与实时预览](docs/images/appearance.png)

</details>

<details>
<summary>更多输入方式与常用快捷键</summary>

- 全拼和 7 种双拼方案，支持模糊音、拼写纠错和简繁切换。
- 可选装中文维基百科、网络热词和萌娘百科词库。英文技术词支持离线补全。
- 全拼下输入 `ujinjinjin` 查「鑫」，输入 `ux4e2d` 查「中」。用 `v` 模式算数，或用 `rq`、`sj`、`xq` 输入日期、时间和星期。

| 操作 | 默认快捷键 |
| --- | --- |
| 切换中英文 / 临时中文优先 | 单按 `Shift` / `Ctrl+Alt+Space` |
| 切换中英文标点 / 简繁体 | `Ctrl+.` / `Ctrl+Shift+F` |
| 翻页 / 单字优先 | `-`、`=` 或滚轮 / `Tab` |
| 按音节移动 / 删除整音节 | `Ctrl+←`、`Ctrl+→` / `Ctrl+Backspace` |
| 遗忘高亮候选 / 按编号遗忘候选 | `Ctrl+Delete` / `Ctrl+Shift+1–9` |

</details>

## 下一步验证与反馈

遇到中英文判断不符合预期的情况，欢迎[提交问题](https://github.com/iyuzhang/modern-ime/issues)。请附上应用名称、输入模式、脱敏后的按键顺序、期望和实际结果。多显示器、动态缩放及 Wayland 下的使用反馈尤其有帮助。

如果 Modern IME 让你在 Linux 上输入中文更顺手，欢迎给项目点一颗 Star。

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [架构与数据流](docs/architecture.md) · [贡献指南](CONTRIBUTING.md) · [变更日志](CHANGELOG.md) · [MIT](LICENSE)
