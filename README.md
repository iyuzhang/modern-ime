# Modern IME

**为 Ubuntu / Linux 打造的现代 Fcitx5 中文输入法：智能中英混输、全拼/双拼、一键开源大词库、离线语音听写与高颜值主题，开箱即用。**

在终端输入 `git status`、`llm` 或 `std::vector`，原文直接排首位（代码结构自动直通，纯小写词永不半路截断），标点保持半角；回到文档打 `nihao,shijie.`，中文整句与全角标点自动到位。想说一段话时，按住 `F8`，松开即可提交带标点的文字。

**Ubuntu 24.04 x86_64** · 已在 **KDE Plasma 5.27 / X11** 验证 · **Wayland** 自动适配原生面板

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [**下载 .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.3.0/modern-ime_0.3.0_amd64.deb) · [发布说明与校验文件](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0) · [使用手册](docs/usage.md) · [English](README.en.md)

![真实录屏：git status 原样上屏，输入 nihaoshijie 后出现中文候选，按空格提交“你好世界”](docs/images/mixed-input.gif)

*同一个输入框内直接输入 `git status` 与中文拼音，无需手动切换输入法。*

## 核心特性

| 维度 | 能力 |
| --- | --- |
| **智能中英与离线补全** | 强代码结构（大写/驼峰、数字、符号、路径）自动直通；纯小写开发词与个人英文排首位且永不截断前缀（`ll`/`llm`、`tr`/`true`、`key`/`keyi` 互不冲突）。内置离线英文与技术词前缀补全（自适应大小写），智能标点在中英文与数字间自动切换全/半角。 |
| **全拼、双拼与智能纠错** | 支持全拼及 **7 种内置双拼**（小鹤、自然码、微软、紫光、智能ABC、中文之星、拼音加加）；内置常见与高级拼写纠错（`gn/ng`、`ue/ve`、换位/漏打）及 14 项可配置模糊音。 |
| **整句学习与一键大词库** | 实时更新动态用户词典与二元语言模型历史，新词直接参与整句解码；设置页支持**一键安装并校验社区开源大词库**（中文维基百科 `zhwiki`、网络热词 `web-slang`、萌娘百科 `moegirl`），零重启秒级热重载，支持自定义词库与备份导入导出。 |
| **高效编辑、拆字与快捷输入** | 音节级光标编辑、**`Tab` 单字优先过滤**、以词定字、一键/右键遗忘错词、简繁切换、可选联想词；内置 `rq`/`sj`/`xq` 日期时间、拼音 Emoji、`v` 模式（金额大写/算式）、全拼 `u` 模式（部件拆字注音如 `ujinjinjin→鑫`、`ux` Unicode 码点、分类符号）及 `{date}`/`{time}` 动态短语模板。 |
| **离线语音与全新暗色界面** | 本地流式语音识别（按住 `F8` 说话，松开自动恢复标点，音频仅驻留内存）；提供 **12 套候选窗主题**（支持滚轮翻页、右键遗忘、HiDPI 与 Wayland 原生面板回退）以及全新暗色设置中心（带实时候选预览与结构化诊断）。 |

![Modern IME 新版暗色外观设置页，展示实时候选预览与 12 套主题](docs/images/appearance.png)

*新版暗色设置中心支持实时预览 12 套主题、一键安装大词库与结构化诊断；完整功能见[使用手册](docs/usage.md)。*

## 常用快捷键

| 操作 | 默认按键 |
| --- | --- |
| 单按切换中英文 / 临时中文优先 | 单按 `Shift` / `Ctrl+Alt+Space` |
| 切换中英文标点 / 切换简繁体 | `Ctrl+.` / `Ctrl+Shift+F` |
| 候选翻页 / 以词定字 / 单字优先过滤 | `-` `=`（或滚轮、`PgUp`/`PgDn`） / `[` `]` / `Tab` |
| 预编辑区光标编辑 / 删整音节 | `Ctrl+←/→`、`Home`/`End`、`Delete` / `Ctrl+BackSpace` |
| 遗忘或屏蔽错误候选 | `Ctrl+Delete`、`Ctrl+Shift+1–9` 或右键点击候选 |
| 按住离线说话 / 原样提交 / 取消 | `F8` / `Enter` / `Esc` |

## 安装与试用

其他桌面环境的验证进度见[兼容性记录](docs/status.md)。

1. 从 [v0.3.0 Release](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0) 下载 `modern-ime_0.3.0_amd64.deb` 和 `SHA256SUMS`。
2. 在下载目录运行：

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.3.0_amd64.deb
   ```

3. 从应用菜单打开 **Modern 输入法**，点击 **启用 Modern IME**，在 Fcitx 中选中它即可开始输入。

## 开发与文档

[从源码构建](docs/development.md) · [使用手册](docs/usage.md) · [架构与数据流](docs/architecture.md) · [兼容性记录](docs/status.md) · [贡献指南](CONTRIBUTING.md) · [变更日志](CHANGELOG.md) · [MIT](LICENSE)
