# Modern IME

**为 Ubuntu / Linux 打造的现代 Fcitx5 中文输入法：智能中英混输、全拼/双拼、离线语音听写与高颜值主题，开箱即用。**

在终端输入 `git status` 或 `std::vector`，原样上屏且标点保持半角；回到文档打 `nihao,shijie.`，中文候选与全角标点自动到位。想说一段话时，按住 `F8`，松开即可提交带标点的文字。

**Ubuntu 24.04 x86_64** · 已在 **KDE Plasma 5.27 / X11** 验证 · **Wayland** 自动适配原生面板

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [**下载 .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.2.1/modern-ime_0.2.1_amd64.deb) · [发布说明与校验文件](https://github.com/iyuzhang/modern-ime/releases/tag/v0.2.1) · [使用手册](docs/usage.md) · [English](README.en.md)

![真实录屏：git status 原样上屏，输入 nihaoshijie 后出现中文候选，按空格提交“你好世界”](docs/images/mixed-input.gif)

*同一个输入框内直接输入 `git status` 与中文拼音，无需手动切换输入法。*

## 核心特性

| 维度 | 能力 |
| --- | --- |
| **智能中英与标点** | 自动识别命令、路径、代码结构并按应用学习偏好；拼音续写前缀（如 `key` / `keyi`）不误截断。写中文自动全角标点与成对引号，数字（`3.14`）、代码（`std::vector`）与终端自动半角。 |
| **全拼、双拼与模糊音** | 支持全拼及 **7 种内置双拼**（小鹤、自然码、微软、紫光、智能ABC、中文之星、拼音加加）；内置常见拼写纠错（`gn/ng`、`ue/ve`）与 14 项可配置模糊音。 |
| **整句学习与词库生态** | 实时更新动态用户词典与二元语言模型历史，新词直接参与整句解码；自动加载 CJK Ext-B，支持在 `~/.local/share/modern-ime/dicts/` 放入第三方 `.dict`/`.txt` 词库（如 zhwiki、moegirl），支持词库搜索与备份导入导出。 |
| **高效编辑与快捷输入** | 支持预编辑分词显示与光标编辑、以词定字、一键遗忘错词、简繁切换、可选联想词；内置 `rq`/`sj`/`xq` 日期时间、拼音 Emoji 与 `v` 模式（数字/金额大写、中文日期、四则算式如 `v(12+8)*3`）。 |
| **离线语音与现代外观** | 本地流式语音识别（按住 `F8` 说话，松开自动恢复标点，音频仅驻留内存）；提供 **12 套候选窗主题**（含动态大图标），支持鼠标选词/翻页与 HiDPI，Wayland 下自动回退 Fcitx5 原生面板精准跟随光标。 |

![Modern IME 外观设置页，展示 12 套主题与动态角色候选窗预览](docs/images/appearance.png)

*12 套候选窗主题与字号、圆角、不透明度实时预览；更多语音与使用说明见[使用手册](docs/usage.md)。*

## 常用快捷键

| 操作 | 默认按键 |
| --- | --- |
| 单按切换中英文 / 临时中文优先 | 单按 `Shift` / `Ctrl+Alt+Space` |
| 切换中英文标点 / 切换简繁体 | `Ctrl+.` / `Ctrl+Shift+F` |
| 候选翻页 / 以词定字（首字·尾字） | `-` `=`（或 `PgUp`/`PgDn`） / `[` `]` |
| 预编辑区光标编辑 / 删整段 | `Ctrl+←/→`、`Home`/`End`、`Delete` / `Ctrl+BackSpace` |
| 遗忘或屏蔽错误候选 | `Ctrl+Delete` 或 `Ctrl+Shift+1–9` |
| 按住离线说话 / 原样提交 / 取消 | `F8` / `Enter` / `Esc` |

## 安装与试用

其他桌面环境的验证进度见[兼容性记录](docs/status.md)。

1. 从 [v0.2.1 Release](https://github.com/iyuzhang/modern-ime/releases/tag/v0.2.1) 下载 `modern-ime_0.2.1_amd64.deb` 和 `SHA256SUMS`。
2. 在下载目录运行：

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.2.1_amd64.deb
   ```

3. 从应用菜单打开 **Modern 输入法**，点击 **启用 Modern IME**，在 Fcitx 中选中它即可开始输入。

## 开发与文档

[从源码构建](docs/development.md) · [使用手册](docs/usage.md) · [架构与数据流](docs/architecture.md) · [兼容性记录](docs/status.md) · [贡献指南](CONTRIBUTING.md) · [变更日志](CHANGELOG.md) · [MIT](LICENSE)
