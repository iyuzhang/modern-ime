# 兼容性与验证记录

[English](#english) · [安装](../README.md) · [首次启用](usage.md#第一次打开) · [复现测试](development.md) · [报告问题](../CONTRIBUTING.md)

本页跟踪 **0.5.0 候选版**。请先核对 `modern-ime-settings --version`。下文的测试包含开发分支中的改动，[0.4.0](https://github.com/iyuzhang/modern-ime/releases/tag/v0.4.0) 的界面、安装包和行为有所不同。

## 先看桌面环境

| 场景 | 建议 |
| --- | --- |
| Ubuntu GNOME Wayland | 从应用菜单打开「Modern 输入法」。有多个输入源时，先看[保留输入源](usage.md#登录时使用-fcitx-5)的提示，再启动 Fcitx 5。若之前已被替换，需在 GNOME 设置中重新添加。 |
| KDE Plasma Wayland | 在系统的「虚拟键盘」中选 Fcitx 5，让 Plasma 启动它。重新登录后若提示输入模块冲突，参见[排查与恢复](usage.md#plasma-wayland-的输入模块提示)。候选窗外观取决于面板。 |
| X11 | 默认使用自绘候选窗，可选择角色和动效。应用使用自己的候选列表时，显示效果可能不同。 |
| 无法确认当前输入框是否已启用 | 打开设置的试打区，输入 `nihao` 后按空格，再在目标应用重复。如果只有试打区能输入，先检查应用的输入法前端、登录设置和沙箱权限。 |

## 有哪些已知差异

- **Firefox Snap**　在 Ubuntu 24.04 GNOME Wayland 测试机上，保留默认输入模块并使用[登录启动项](usage.md#ubuntu-gnome-的登录设置)时，从程序坞启动的 Firefox Snap 可以输入中文。用「语言支持」切换到 Fcitx 5 后，Firefox Snap 没有连上 GTK 输入法模块。先保存网页内容，按 `Ctrl+Q` 并确认完全退出，再用 `Alt+F2` 运行 `env GTK_IM_MODULE=wayland firefox`，本次启动可恢复输入。需要恢复登录设置时，回到「语言支持」选回原框架并重新登录。[上游记录](https://github.com/ubuntu/gnome-sdk/issues/390)
- **自动空格**　原生 Wayland 下的部分编辑器和终端没有提供足够的光标或文字信息。在 Sway 中用 VS Code 写 `可以使用 std::vector`，可以在 `shiyong` 后连按两次空格，分别用于选词和插入空格。Chromium 中用左 Shift 切到系统英文键盘再切回时，也可能要自己补空格。
- **离开输入框**　请先选好词，或按 `Enter` 保留原文。默认请求应用取消未完成的拼音。部分客户端会自行提交预编辑文字，建议用自己的编辑器验证后再开启失焦提交。
- **候选顺序**　全拼、双拼、个人词库和系统词典都会影响排序。例如同音词「回复」和「恢复」需要结合实际语境选取。数字与候选编号冲突时，可以调整[数字键用途](usage.md#数字等号和标点)。
- **听写**　可选的离线识别以普通话为主。提交前请核对专名、英文和数字。虚拟麦克风测试无法覆盖蓝牙切换、物理按键、噪声或不同口音。

## 哪些结果可以复核

构建结果以[相应提交的工作流](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml)为准。安装测试使用新建账号、独立会话和虚拟显示器。下表同时列出 CI 和另外运行的应用测试，后者不会在每次提交时自动执行。

| 范围 | 环境与结果 |
| --- | --- |
| 构建和安装 | [edfe01a 的 CI](https://github.com/iyuzhang/modern-ime/actions/runs/51930590272) 通过 Ubuntu 24.04、Ubuntu 26.04、Debian 13 的 amd64 和 arm64 构建及装卸检查。另有无下载器构建、UBSan、原生 Wayland 和发布文件校验。 |
| 本地重建 | 在上述三个系统的 amd64 环境中，从同一提交的各套 `.dsc` 换目录和时区重建，`.deb`、`.dsc` 和两份源码归档与各自第一次本地构建逐字节一致。在 Debian sid 中用 `sbuild` 构建，`piuparts` 验证安装和清除，`autopkgtest` 验证已安装的 GTK 前端。 |
| 编辑器和办公软件 | 该提交的 Debian 13 amd64 包在 gedit、Mousepad、FeatherPad、Firefox ESR、LibreOffice Writer 和 Calc、终端及设置页跑了 65 组检查。首次有两组异常，Firefox 文本正确但仍报告预编辑，FeatherPad 窗口等待超时。单独复测这两组后，合计 535 项通过，含重复操作。 |
| 命令与参数 | 用同一个包在 gedit、Mousepad、FeatherPad 和 Firefox ESR 中实测。240 次命令与参数输入和 20 次移动光标后的输入均符合预期。其中 Firefox ESR 分别用了两种键入速度。 |
| 另外测试的浏览器与 IDE | Chromium 沙箱中 74 项通过 73 项。用本地构建的 Debian 13 包在 VS Code 1.151.1 中测试 16 项常见输入，X11 通过 16 项，Sway 原生 Wayland 通过 14 项。未通过的项目都涉及上文的自动空格。VS Code 常规测试键间隔为 85 毫秒。另用 16 毫秒间隔重复输入 7 组内容各 3 次，X11 通过 21 项，Sway 通过 15 项。 |
| GNOME Wayland | 使用 [CI #51](https://github.com/iyuzhang/modern-ime/actions/runs/51831202559) 的包，在 Ubuntu 24.04、26.04 和 Debian 13 的中文虚拟桌面验证首次启用、文本编辑器保存和读回、保留两个输入源，以及重启后使用 Fcitx 5 和恢复 IBus。Ubuntu 26.04 用诊断页添加和移除登录启动项。Debian 13 另测了只有美式键盘的首次启用。 |
| 桌面与缩放 | 20bd547 在 Debian 13 本地构建，嵌套 KWin 6.3.6 验证 GTK 与 Qt 输入和 150%、200% 缩放。实体多显示器切换仍需验证。 |
| Plasma 首次启用 | [CI #53](https://github.com/iyuzhang/modern-ime/actions/runs/51886663348) 的 Debian 13 amd64 包在中文 Plasma 6.3.6 虚拟机上通过设置页进入「虚拟键盘」，在 KWrite 保存并读回中英文混排及同音词。重启后再次验证混排。 |
| 中英连打 | [CI #56](https://github.com/iyuzhang/modern-ime/actions/runs/51930590272) 的 Ubuntu 24.04 包在 GNOME Wayland 虚拟桌面通过[两行示例](images/README.md)的保存与读回。保留输入源并添加登录启动项后，重新登录，在 Firefox Snap 里输入 `dakaigithubkankan` 再按一次空格，得到「打开 GitHub 看看」。 |

这些结果只反映列出的操作和环境。桌面实测主要使用 x86_64。arm64 有原生 CI，语音样例另在模拟环境中运行。测试项目的通过比例无法用来估算其他应用的兼容率。

- [开发与打包](development.md)列出构建命令、CTest、原生 Wayland 和装包后的检查步骤。
- [听写验收](voice.md#开发者验收)分别说明单条样音、重复会话和完整语料的测法。
- [截图与录屏说明](images/README.md)列出演示用的按键、版本和主题。

## English

These notes cover the **0.5.0 release candidate**. Check `modern-ime-settings --version` first. The [CI run for edfe01a](https://github.com/iyuzhang/modern-ime/actions/runs/51930590272) covers amd64 and arm64 builds and installation tests on Ubuntu 24.04, Ubuntu 26.04 and Debian 13. Local amd64 rebuilds from the three source packages produced byte-identical binary packages after changing the build directory and time zone. On Chinese GNOME Wayland desktops in x86_64 VMs, the [CI #51 packages](https://github.com/iyuzhang/modern-ime/actions/runs/51831202559) for all three systems passed activation, text editing, login with Fcitx 5 and a return to IBus while retaining both GNOME input sources. Interactive desktop tests primarily used x86_64. On Ubuntu 24.04, CI #56 also passed the [two-line example](images/README.md) in GNOME Text Editor and the GitHub example in Firefox Snap after signing in again.

- On GNOME Wayland, open **Modern IME** before starting Fcitx 5. The option to keep GNOME input sources can be used on its own. It disables Fcitx’s XKB override for this account across Wayland desktops. If you plan to keep using Fcitx 5, leaving this protection in place helps preserve your input sources. To undo it, save your work, exit Fcitx 5 (`fcitx5-remote -e`), then choose **Diagnostics → Undo input source protection** before uninstalling. This restores only the XKB setting. Starting Fcitx 5 again may replace your GNOME input sources. If the setting was already off or another tool removed the comment in `~/.config/fcitx5/conf/wayland.conf`, the undo button will be unavailable.
- On Plasma Wayland, choose **Fcitx 5** under **System Settings → Virtual Keyboard** and click **Apply**. On Debian 13 with Plasma 6.3.6 and [CI #53](https://github.com/iyuzhang/modern-ime/actions/runs/51886663348), KWrite accepted Chinese and commands before and after a reboot. Use `Ctrl+Space` to switch in the editor.
- If Fcitx warns that GTK and Qt input modules are also set, see [Fcitx’s Plasma guidance](https://fcitx-im.org/wiki/Using_Fcitx_5_on_Wayland#KDE_Plasma). On Debian, note your existing [im-config](https://manpages.debian.org/trixie/im-config/im-config.8.en.html) selection before trying the desktop default (`none`). Keep Fcitx 5 selected in Plasma. Sign out and back in, then check both native and XWayland apps. With this setting native KWrite worked, while KWrite forced to use XWayland needed `QT_IM_MODULE=fcitx` for that app. To undo the change, restore your previous selection and sign in again. Removing Modern IME leaves Fcitx 5 installed. In a keyboard-only session, choosing **None** in Plasma and `none` in `im-config` stopped Fcitx 5 from starting on the next login. Keep it enabled if you use other Fcitx input methods.
- If you start Fcitx 5 manually after every GNOME Wayland login, look for **Add startup entry** in **Diagnostics**. On Ubuntu 26.04, [im-config no longer starts input methods on Wayland](https://bugs.debian.org/cgi-bin/bugreport.cgi?bug=1052005). The optional entry starts Fcitx 5 for this account and may take over input from IBus. It pauses if input source protection is off or another Fcitx 5 launcher is detected. Use **Remove startup entry** to undo it. This leaves your current session and source protection unchanged. On Ubuntu 24.04, prefer **Add startup entry** when available. This keeps the default input modules, which worked with Firefox Snap launched from the dock. If you already have an [im-config](https://manpages.ubuntu.com/manpages/noble/man8/im-config.8.html) selection in `~/.xinputrc`, continue using that tool or **Language Support**. An explicit selection there pauses the startup entry on this desktop.
- If Firefox Snap stops accepting Chinese after you switch to Fcitx 5 at login on Ubuntu 24.04 GNOME Wayland, save your work, quit Firefox completely and start it with `env GTK_IM_MODULE=wayland firefox` for that session. To undo a login change, select the previous framework in Language Support, sign out and sign in again.
- When an app withholds surrounding text or caret movement, use an explicit space. In VS Code on Sway, type `keyi`, Space, `shiyong`, Space twice, then `std::vector`. The first Space after `shiyong` selects 使用. The second inserts the space. Chromium may also need a space after a global switch to the US keyboard. With a local Debian 13 build in VS Code 1.151.1, 16 of 16 checks matched on X11 and 14 of 16 on Sway at 85 ms between keys. In a separate set of seven sequences repeated three times at 16 ms, 21 matched on X11 and 15 on Sway.
- Before switching focus, select a candidate or press Enter to keep the literal input. The default asks clients to cancel unfinished input. Some applications handle composition on their own.
- Optional dictation targets Mandarin. Check names, English and numbers before sending. Physical headsets, noise and multi-monitor changes need separate testing.

If you see a difference, include your desktop, display protocol, Fcitx version, application and a short sequence of synthetic keystrokes in a [bug report](../CONTRIBUTING.md). Leave personal text, recordings and dictionary files out of the report.
