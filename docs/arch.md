# Arch Linux

[中文](#安装到当前账号) · [English](#per-user-installation) · [构建命令 / Build commands](#build) · [登录启动项 / Startup entry](#autostart)

## 安装到当前账号

适用于已更新的 Arch Linux x86_64。请在项目源码目录操作。已安装 Modern IME 系统包时，请继续用包管理器管理。

**GNOME Wayland 用户请在安装依赖前阅读。** [Arch 的 Fcitx 5 包](https://archlinux.org/packages/extra/x86_64/fcitx5/files/)自带登录启动项。即使 Modern IME 还没编译完，下次登录时 Fcitx 5 也可能接管输入并将 GNOME 输入源替换为单一键盘布局。请先记下输入源和顺序。要继续使用 IBus，在首次注销前[暂停系统启动项](#autostart)。

1. 运行[构建命令](#build)。只有安装依赖需要管理员权限。脚本会编译、测试，然后安装到个人目录。
2. **注销前**打开 `~/.local/bin/modern-ime-settings`。在 GNOME Wayland 的「诊断」（`Alt+7`）中，若需保留多个输入源，选择「保留 GNOME 输入源…」并确认。等看到已保存的提示。即使本地服务尚未连接，也能保存这项设置。如果保存失败，先[暂停系统启动项](#autostart)，避免下次登录丢失输入源。
3. 保存工作并重新登录。打开「Modern 输入法」。如果暂停了自动启动，先点「启动 Fcitx 5」。确认后 Fcitx 5 可能接管本次会话的输入。选择「启用并试打」。输入 `nihao` 和空格，确认得到「你好」。在文本编辑器用 Fcitx 切换键（通常是 `Ctrl+Space`）再试一次。

保留输入源会[关闭 Fcitx 5 覆盖系统键盘设置的选项](usage.md#登录时使用-fcitx-5)，影响当前账号的所有 Wayland 会话。临时试用无需添加登录启动项。要切回 IBus，先在「诊断」移除自己添加的启动项（包括已暂停的），再[暂停系统启动项](#autostart)并重新登录。已经丢失的输入源需在 GNOME 键盘设置中补回。

要移除个人安装，先还原改过的共享配色。在 Fcitx 运行时打开「Fcitx 配置」，将 Modern IME 移出分组并应用。若缺少图形工具，可选装 `fcitx5-configtool`。若要恢复原有登录方式和键盘设置，先按上文切回 IBus，再在卸载前[撤销输入源保护](usage.md#撤销输入源保护)。最后用原账号运行 `./tools/uninstall-user.sh`。脚本保留系统依赖、词库和 Fcitx 设置。

## Per-user installation

Start in the project source directory on an up-to-date x86_64 system. If Modern IME is already installed system-wide, keep using your package manager.

**On GNOME Wayland, check this before installing dependencies.** [Arch’s Fcitx 5 package](https://archlinux.org/packages/extra/x86_64/fcitx5/files/) includes a startup entry. At the next sign-in, Fcitx 5 can take over input and replace the GNOME input sources with a single keyboard layout, even if the Modern IME build never finishes. Note your sources and their order first. To stay with IBus, [disable that entry for your account](#autostart).

1. Run the [build commands](#build). Only the dependency installation needs administrator privileges. The script builds, tests and installs for your account.
2. **Before signing out**, run `~/.local/bin/modern-ime-settings`. On GNOME Wayland, open **Diagnostics** (`Alt+7`) and choose **Keep GNOME input sources…** to preserve multiple sources. Wait for the save confirmation. This works even if the local service is offline. If saving fails, [disable the system startup entry](#autostart) before signing out.
3. Save your work, sign out and back in, then open Modern IME. If you disabled automatic startup, choose **Start Fcitx 5**. Confirming may let Fcitx 5 take over input for this session. Choose **Enable and try**, type `nihao` and press Space for 你好. Repeat in a text editor after switching to Modern IME, usually with `Ctrl+Space`.

Keeping sources disables Fcitx 5’s system keyboard override for this account across Wayland sessions. A temporary trial needs no additional startup entry. To return to IBus, use **Diagnostics** to remove any entry you added in Modern IME, even if paused. Then [disable the system entry](#autostart) and sign back in. Re-add any missing sources in GNOME’s keyboard settings.

To remove the local build, restore any shared colors you changed. While Fcitx is running, open **Fcitx Configuration**, remove Modern IME from your group and apply the change. The optional `fcitx5-configtool` package provides this window. To restore the previous keyboard setting, first return to IBus, check that Fcitx 5 has exited and choose **Undo input source protection…** in **Diagnostics**. Then run `./tools/uninstall-user.sh` as the same user. System dependencies, dictionaries and Fcitx settings stay in place.

## Build

```bash
sudo pacman -S --needed base-devel cmake ninja boost qt6-base qt6-declarative qt6-svg qt6-tools \
  fcitx5 fcitx5-gtk fcitx5-qt libime libpipewire libpulse opencc sqlite noto-fonts-cjk \
  dbus glib2 catch2 appstream desktop-file-utils xdotool xorg-server-xvfb xorg-xauth xorg-xkbcomp \
  curl ca-certificates bzip2
CMAKE_BUILD_PARALLEL_LEVEL=2 ./tools/install-user.sh build-user
```

## Autostart

仅适用于系统启动项 `/etc/xdg/autostart/org.fcitx.Fcitx5.desktop`。在 `~/.config/autostart/`（或自定义的 `$XDG_CONFIG_HOME/autostart/`）中**新建**同名文件。若已有同名文件或链接，请沿用原有管理工具，不要覆盖。写入以下完整内容，保存工作并重新登录。选择原来的 IBus 输入法，在编辑器试打。

These steps apply to `/etc/xdg/autostart/org.fcitx.Fcitx5.desktop`. Create a file with the same name in `~/.config/autostart/` or `$XDG_CONFIG_HOME/autostart/` if set. If a file or symlink already exists, use its original management tool and leave it intact. Use the complete text below. Save your work, sign out and back in, then test your IBus engine in an editor.

```ini
[Desktop Entry]
Type=Application
Name=Fcitx 5
Exec=/usr/bin/fcitx5
Hidden=true
```

要重新启用系统启动项，先确认输入源保护已开启。将刚创建的个人文件移出启动目录，再重新登录。

To restore the system entry, check that input source protection is on, move only the file you created out of the autostart directory and sign back in.

[桌面启动项优先顺序 · Desktop Application Autostart Specification](https://specifications.freedesktop.org/autostart/latest/)
