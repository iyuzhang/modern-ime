# 贡献 Modern IME

## 报告问题

在 [GitHub Issues](https://github.com/iyuzhang/modern-ime/issues) 里先搜索同类问题，再提供以下信息：

- Modern IME 版本或提交、发行版、Fcitx5 版本、桌面环境与 X11/Wayland 会话类型。
- 受影响的应用、输入模式、精确按键顺序、预期结果和实际结果。用无隐私的示例替换原输入。
- 候选窗问题请附显示缩放比例。语音问题请附模型名称、麦克风类型及界面错误提示。公开日志前请检查其中的用户名、设备名和路径。

## 提交修改

1. 阅读[架构与关键约束](docs/architecture.md)，确认改动影响按键、候选窗、设置或语音链路的哪一段。
2. 按[开发文档](docs/development.md)安装依赖，使用 Release 构建运行 CTest。涉及窗口、焦点或语音会话时，使用自带的私有 D-Bus/Xvfb 测试。
3. 在 PR 里记录改动原因、复现或验收步骤、已验证环境。涉及可见交互时附上真实界面截图。涉及行为、默认设置或兼容范围时同步更新文档。

GitHub Actions 会在 Ubuntu 24.04 构建、测试并验证 Debian 包安装。真实桌面、麦克风和模型的验证结果可在 PR 中补充。
