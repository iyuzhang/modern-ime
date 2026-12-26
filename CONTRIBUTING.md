# 参与 Modern IME

[English](#contributing) · [隐私说明](PRIVACY.md) · [私下报告安全问题](SECURITY.md)

## 反馈一个输入问题

在 [Issues](https://github.com/iyuzhang/modern-ime/issues) 搜索类似现象。如果没有，欢迎提交一段能重复的操作。按键顺序最有帮助。下面这个例子说明需要区分的两条路径。

| 起点 | 按键 | 想要的结果 |
| --- | --- | --- |
| 智能混合、全拼、空白文本框 | `k e y Enter` | 原样输入 `key` |
| 同样条件 | `k e y i Space` | 输入「可以」 |

请注明实际结果、版本、发行版、桌面、X11 或 Wayland、应用及其安装方式。可以在设置里按 `Alt+7`，点击「复制诊断摘要」。涉及候选窗时请注明缩放比例，涉及听写时请注明模型和错误提示。

请用虚构的词语复现。截图前检查输入框、候选、应用标题和设备名。无需上传个人词库、备份、录音或完整系统日志。

## 提交修改

1. 阅读[架构与数据流](docs/architecture.md)和[构建与测试](docs/development.md)。先记录当前结果，再用同样的操作验证改动。
2. 修复输入行为时，补充失败用例和一个不应受影响的对照。涉及焦点、按键或候选窗时，可使用仓库的独立会话测试。在真实应用试打时，请说明应用、版本与会话类型。
3. 运行相关 CTest，提交前再跑完整测试。界面改动请检查中文和英文，附上真实截图。涉及默认设置、资源下载、个人数据或软件包依赖时，同步更新说明。
4. 在 PR 中概述影响范围、验证结果及仍需复核的部分。没有设备或系统可验证的情况请直接标出。

适合从小处开始的改进包括补充双拼反例、验证应用兼容性、修正英文翻译和复核安装步骤。

## Contributing

Search [existing issues](https://github.com/iyuzhang/modern-ime/issues) first. Use invented words and give the exact keys, expected text and actual result. Include the version, input mode, Pinyin scheme, distribution, desktop, X11 or Wayland, and the application's package source. In Settings, press `Alt+7` and choose **Copy summary** for a short diagnostic report. Please omit personal dictionaries, backups, recordings and unreviewed logs. Use the [private reporting instructions](SECURITY.md) for security concerns.

For changes, review the [architecture](docs/architecture.md) and [developer guide](docs/development.md). Include a failing example and a nearby case that must keep working. Run relevant CTest cases and the full suite before submitting. For UI work, check Chinese and English and include a screenshot. Document dependency, download and data handling changes. Describe your test environment, the observed results and anything you could not verify.
