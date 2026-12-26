# 本地数据与隐私

[English](#data-and-privacy) · [私下报告安全问题](SECURITY.md)

Modern IME 在本机生成候选和识别语音。键盘输入无需账号或网络。项目没有遥测、云端识别或自动同步功能。**自动学习默认开启**，你可以在「词库」关闭。输入法需要处理你在应用中键入的内容，个人词库和备份含有可读的文字。

## 我输入的内容会去哪里？

| 操作 | 本机处理和保存的内容 |
| --- | --- |
| 输入、选词 | Fcitx 插件接收按键。应用提供光标附近的文字时，插件用它判断空格、标点和编辑位置，也用它确认刚选的词是否仍在光标前，以便临时调整同音词顺序。候选和预编辑内容可传给同一桌面会话中的面板。 |
| 自动学习 | 符合条件的选择会留下读音、文字、次数、时间以及中英文选择偏好。偏好可以关联应用标识，例如编辑器的程序名。libime 也可以保留用户词典和组词历史。 |
| 查词与试打 | 「无需启用，先试试」使用系统词典和内置补充词表，点复制会把所选文字放进系统剪贴板。「试打」走实际输入路径，遵循与其他应用相同的学习设置。 |
| 听写 | 选择麦克风后，识别模型可以预先载入。听写时才打开音频流，结束时释放。音频在内存里处理，Modern IME 不保存录音或听写记录。整理语音期间，接着选好的词临时留在当前输入框的内存中，不参与学习，切换输入框后丢弃尚未提交的内容。确认上屏的文字交给目标应用。符合条件的个人词条会生成本地热词文件。 |
| 诊断 | 「诊断 → 复制诊断摘要」把版本、显示平台和状态标志放进剪贴板，排除路径、设备名和输入内容。服务日志记录启动、状态和错误代码，也会输出到标准错误。 |

输入框类型依赖应用及输入框架正确标记。密码框直接透传按键。仅标记为敏感的输入框仍可用本机拼音转换，候选由 Fcitx 原生面板显示。两者都会停用学习、外部自绘候选窗和听写。标记为邮箱或网址的字段也会跳过自动学习。普通文本框里的密钥和私人信息可能没有任何标记。处理这类文字时，可以关闭自动学习或切换到系统键盘。

Fcitx、设置、候选窗、服务和听写进程在当前登录会话中协作，部分内容会经过[会话 D-Bus](https://dbus.freedesktop.org/doc/dbus-specification.html)。请只在可信的账号和桌面环境中使用。其他同账号程序、剪贴板历史、目标应用、磁盘备份和系统日志有各自的保留方式。

## 怎样查看和清理？

下表列出默认目录。若你设置了 [XDG 目录](https://specifications.freedesktop.org/basedir-spec/latest/)，请使用相应的配置、数据或状态目录。

| 位置 | 内容 |
| --- | --- |
| `~/.config/modern-ime/` | `config.json` 包含快捷键、选用的模型、麦克风标识等设置。界面语言保存在 `interface-language`。 |
| `~/.local/share/modern-ime/` | `user.db`、SQLite 辅助文件、`libime/`、`voice-hotwords.txt` 和手动导出的 `lexicon-backup.json`。同一目录下的 `dicts/`、`models/` 和 `runtime/` 存放额外资源。 |
| `~/.local/state/modern-ime/` | `classic-colors.json` 用于还原配色。`modern-ime.jsonl` 达到约 1 MiB 后轮换，保留上一份 `.1`。 |
| `~/.config/autostart/modern-ime-fcitx5.desktop` | 仅在你确认添加登录启动项后创建。可在「诊断」移除本工具创建且内容未变的启动项。[登录设置与撤销](docs/usage.md#登录时使用-fcitx-5) |
| `~/.config/fcitx5/conf/wayland.conf` | 确认保留 GNOME 输入源后，若需修改键盘覆盖选项，在同一文件中用一行注释记录原状态。退出 Fcitx 5 后可在「诊断」[撤销](docs/usage.md#撤销输入源保护)。 |
| `~/.local/share/fcitx5/themes/modern-ime-*/` | 你主动导出或应用的主题。 |

- 「词库 → 自动学习」控制后续学习。关闭后，已有词条仍可参与候选。
- 「词库 → 清空学习」清除自动学习的普通词条、选词统计、动态词典历史和中英文偏好。手动词条、固定词、短语、屏蔽项和备份会保留。请按需单独删除。此操作无法撤销。
- 导出的 JSON 是明文，包含个人词条和学习统计。导出会覆盖同名文件。分享、同步或清除本机数据前，请检查是否另有副本。
- 卸载系统包会保留个人目录。若使用过共享配色，可先在「外观」还原。请先退出相关进程再手动处理个人文件，详见[使用手册](docs/usage.md)。

## 哪些操作需要联网？

主动下载扩展词库、语音模型或运行库时，下载工具会联系 GitHub、Hugging Face 及其文件分发站点。请求涉及网络地址和所选文件，下载器不会附带输入内容、个人词库或音频。文件会按项目固定的校验值核对。安装系统依赖、用浏览器打开外部链接以及提交反馈会访问相应网站。[听写指南](docs/voice.md)提供离线导入步骤。

## Data and privacy

Modern IME runs keyboard conversion and speech recognition locally. It has no account, analytics, cloud recognizer or automatic sync. **Learning is on by default.** Switch off **Dictionary → Learn as I type** to stop new automatic learning. Existing entries remain available.

- The Fcitx plugin handles keystrokes. When an application supplies surrounding text, the plugin uses it to place spaces and punctuation, track edits and check whether the last word it committed still precedes the caret before ranking homophones. Learned data can include readings, text, counts, timestamps and Chinese or English preferences associated with application identifiers. The practice field follows the same learning settings. The dictionary preview uses the system dictionary and the built-in vocabulary.
- Password fields pass keys through. Fields marked only as sensitive can still use local Pinyin conversion with the native Fcitx panel. Both flags disable learning, the separate Modern IME popup and dictation. Email and URL flags also prevent automatic learning. Applications may omit flags, especially for private text in ordinary fields. For sensitive work, turn off learning or switch to a system keyboard.
- The recognizer may preload a model. It opens the audio stream for dictation and releases it afterwards. Modern IME processes audio in memory and keeps no archive of recordings or transcripts. While speech is being finalized, subsequent selections wait in memory for the same input field. They do not train the personal dictionary. Changing focus discards any pending text. Committed text goes to the target application. Eligible dictionary entries can become speech hotwords.
- Components exchange data on the local desktop, including the session bus. Use a trusted account and desktop. Clipboard managers, applications, other processes running as your user and system backups can retain data independently. **Diagnostics → Copy summary** copies versions, display platform and status flags. Review any additional material before sharing it.

Settings, microphone selection and language live under `~/.config/modern-ime/`. Personal data, downloads and the plain-text `lexicon-backup.json` live under `~/.local/share/modern-ime/`. Status logs and the Classic UI undo record live under `~/.local/state/modern-ime/`. These paths follow the XDG environment. Exported themes live under the Fcitx data directory.

If you choose to keep GNOME input sources, Modern IME records any change it makes to the XKB override in a comment in `~/.config/fcitx5/conf/wayland.conf`. Exit Fcitx 5 and use **Diagnostics → Undo input source protection** to restore the setting.

The optional GNOME Wayland login entry is stored in `~/.config/autostart/modern-ime-fcitx5.desktop`. Use **Diagnostics → Remove startup entry** before uninstalling. If you leave the file in place, reinstalling at the same path can enable it again.

**Dictionary → Clear learning** removes unpinned, unblocked learned entries, selection statistics, user model history and language preferences. Manual entries, pins, phrases, blocked items and backups remain. Check them separately. Uninstalling a system package leaves user data in place.

Optional dictionary, model and runtime downloads contact GitHub, Hugging Face and their file hosts. These requests reveal the network address and the requested files. The downloader verifies pinned checksums and sends no typed text, personal dictionary or audio. Package managers, external links and feedback forms contact their respective services. See [Security reports](SECURITY.md) for private reporting.
