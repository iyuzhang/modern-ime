# Modern IME

**中文写作、Shell 命令、离线听写，一套 Fcitx5 输入法。**

在终端输入 `git status`，命令原样上屏。回到编辑器继续打拼音，中文候选自动出现。想说一段话时，按住 `F8`，松开即可提交带标点的文字。

**Ubuntu 24.04 x86_64** · 已在 **KDE Plasma 5.27 / X11** 验证

[**下载 .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.1.8/modern-ime_0.1.8_amd64.deb) · [发布说明与校验文件](https://github.com/iyuzhang/modern-ime/releases/tag/v0.1.8) · [使用手册](docs/usage.md) · [English](README.en.md)

**自动判断中英文，无需手动切换。** 默认的智能混合模式会让常见英文命令、路径和代码结构原样上屏，普通拼音则会打开中文候选。遇到两种解释都说得通的输入时，可以选中文候选，也可以按 `Enter` 提交原文。

![真实录屏：git status 原样上屏，输入 nihaoshijie 后出现中文候选，按空格提交“你好世界”](docs/images/mixed-input.gif)

*在同一个输入框输入 `git status`，再把 `nihaoshijie` 选成「你好世界」，全程使用智能混合模式。*

## 安装与试用

其他桌面环境的验证进度见[兼容性记录](docs/status.md)。

1. 从 [v0.1.8 Release](https://github.com/iyuzhang/modern-ime/releases/tag/v0.1.8) 下载 `modern-ime_0.1.8_amd64.deb` 和 `SHA256SUMS`。
2. 在下载目录运行：

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.1.8_amd64.deb
   ```

3. 从应用菜单打开 **Modern 输入法**，点击 **启用 Modern IME**，在 Fcitx 中选中它。输入 `nihao`，按空格提交「你好」。

## 三种常用输入

| 场景 | 用法 |
| --- | --- |
| 在代码、文档或终端里混着写 | 常见命令、路径和代码结构自动原样上屏。遇到歧义词可按 `Enter` 提交原文，或按 `Ctrl+Alt+Space` 暂时使用中文优先。 |
| 用拼音写长句 | 逐段选词、整句提交。选过的词句可被本地词库学习，候选窗也支持鼠标选词和翻页。 |
| 按住说话 | 在设置里下载离线模型并选择麦克风。按住 `F8` 看实时转写，松开时补标点并提交。识别在本机运行，音频只在内存中处理。 |

候选窗有 [12 套主题](docs/usage.md#候选窗与主题)，可调字号、圆角和不透明度。个人词库支持导入与导出。

## 开发

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml)

[从源码构建](docs/development.md) · [架构与数据流](docs/architecture.md) · [贡献指南](CONTRIBUTING.md) · [变更日志](CHANGELOG.md) · [MIT](LICENSE)
