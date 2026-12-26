# 开发、打包与验收

[使用手册](usage.md) · [架构](architecture.md) · [验证范围](status.md) · [参与项目](../CONTRIBUTING.md)

想改代码或做发行版包，使用 Git 检出目录。只想试用，先看[安装说明](../README.md)。下文命令在项目根目录执行。构建、测试和安装到个人目录都使用普通账号。

## 从干净环境开始

推荐在 Debian 13、Ubuntu 24.04 或 26.04 中准备一次性开发环境。仓库的 `debian/control` 同时描述编译依赖和测试工具，适合直接交给 apt 解析。

```bash
sudo apt update
sudo apt install --no-install-recommends build-essential git ca-certificates
sudo apt build-dep --no-install-recommends .
```

在 Arch Linux 上，请先看[依赖、个人安装与 GNOME 登录说明](arch.md)。安装 Fcitx 5 后，系统可能会在下次登录时启动它。

从其他发行版移植时，准备 C++20 编译器、CMake 3.28 以上、Ninja、pkg-config、Qt 6.4 以上（Core、DBus、Gui、QML、Quick、Quick Controls、SVG 和翻译工具）、SQLite、OpenCC、PipeWire、Fcitx 5、libime 和 Boost.Iostreams。已测试的下限为 Fcitx 5.1.7、libime 1.1.5。运行时需有拼音词典和语言模型。测试另用 Catch2 3、中文字体、私有 D-Bus、Fcitx Qt 6 前端和 Xvfb 等工具。[Fedora 打包示例](../packaging/fedora/README.md)列有 RPM 依赖。

### 编译与测试

```bash
cmake -S . -B build-release -G Ninja \
  -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release \
  -DMODERN_IME_WARNINGS_AS_ERRORS=ON \
  -DMODERN_IME_REQUIRE_TRANSLATIONS=ON \
  -DMODERN_IME_REQUIRE_X11_TESTS=ON
cmake --build build-release --parallel 4
ctest --test-dir build-release --output-on-failure --no-tests=error
```

这个配置要求能生成英文翻译并运行 X11 测试。首次编译耗时较长，内存紧张时降低并发数。配置、编译和常规测试均无需下载模型、录音或扩展词库。下面的命令便于改动后单独复查。

| 改动范围 | 在 `ctest --test-dir build-release --output-on-failure` 后追加 |
| --- | --- |
| 拼音、混输、词库和响应时间 | `-R 'unit\|lexicon-startup\|keyboard-latency\|fcitx-context'` |
| 主界面、主题、候选定位、字号和点击区域 | `-R 'settings\|candidate-ui\|classic-colors\|fcitx-composition'` |
| 听写状态、设备、失焦取消、模型和词库安装 | `-R 'voice\|installer'` |

耗时基准会报告按键处理时间。只在负载可控的 Release 构建中使用 `MODERN_IME_ENFORCE_LATENCY=1` 检查限值。语音推理和真实音频设备另行测试，见[听写验收](voice.md#开发者验收)。

### 原生 Wayland

在 Debian 13 额外安装以下依赖。需要 Sway 1.10 或更新版本，使用普通用户启动隔离的无显示器会话。

```bash
sudo apt install --no-install-recommends fcitx5-modules gir1.2-gtk-3.0 \
  grim python3-gi sway wtype
cmake -S . -B build-release -DMODERN_IME_ENABLE_WAYLAND_TESTS=ON
cmake --build build-release --parallel 4
ctest --test-dir build-release --output-on-failure --no-tests=error -R fcitx-wayland
```

不要在个人桌面的会话总线上注入候选快照或按键。测试程序通过独立的会话总线、输入法配置和虚拟显示验证上屏结果。真实桌面还需检查窗口移动、跨屏缩放、快捷键冲突和系统输入源。

## 选择一种安装方式

### 构建 Debian 或 Ubuntu 包

在与目标系统版本、架构相同的环境中运行。脚本使用 debhelper 和 `dpkg-buildpackage`，从已跟踪文件创建独立的构建目录，运行测试，产出一个二进制包、一套 Debian 源码包、构建信息和校验清单。新文件要先加入 Git 索引。每次指定空的输出目录，避免选到其他系统的包。

```bash
(
  set -eu
  out=$(mktemp -d "$PWD/dist.XXXXXXXX")
  CMAKE_BUILD_PARALLEL_LEVEL=4 ./tools/build-deb.sh build-package "$out"
  cd "$out"
  sha256sum --strict --check SHA256SUMS
  dpkg-deb --field ./modern-ime_*_"$(dpkg --print-architecture)".deb Package Version Architecture
  printf 'Packages in %s\n' "$out"
)
```

GitHub Actions 的预览包在发行版修订号后加 `~ci.<运行编号>.g<短提交号>`。同一系统上的后续预览会升级已有预览，标签包和本地构建的版本高于同版预览。PR 取实际测试的合并提交号。用 `dpkg-query -W modern-ime` 核对已安装的完整版本，应用的 `--version` 只显示上游版本。

在刚才输出的目录里，用 `sudo apt install ./modern-ime_*_"$(dpkg --print-architecture)".deb` 安装。安装不会替账号改写 Fcitx 分组，也不会全局启用用户服务。打开「Modern 输入法」后，按[首次启用步骤](usage.md)操作。包内提供 D-Bus 按需启动文件和可选的 systemd 用户单元。更新运行中的插件后，保存工作并重新登录桌面。

在专用测试环境中安装后，可以按 `debian/tests/control` 补充依赖，从项目根目录执行下面的检查。前两个测试也可交给 autopkgtest。

```bash
bash debian/tests/installed
bash tests/integration/run_installed_input_smoke.sh
bash tests/integration/run_fcitx_wayland_smoke.sh --installed
```

最后一项还需要上面的 Wayland 依赖。它会在原生输入面板中检查输入，再核对应用收到的文字。

### 只安装到当前账号

若系统包已安装，请继续由包管理器管理。用户安装适合有完整编译环境、需要频繁试验的开发者。除构建依赖外，请按桌面补齐 Fcitx 前端、Qt Wayland、字体和所需的运行工具。可在 Debian 13 使用下列命令。

```bash
sudo apt install fcitx5-config-qt fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 \
  fonts-noto-color-emoji im-config qt6-wayland pulseaudio-utils curl bzip2
CMAKE_BUILD_PARALLEL_LEVEL=4 ./tools/install-user.sh build-user
```

只以普通用户运行安装脚本。它先编译和测试，再将程序装到 `~/.local/bin`、插件装到 `~/.local/lib/fcitx5`。加载配置直接指向个人目录里的插件。桌面启动器、D-Bus 服务等放在 `$XDG_DATA_HOME`（默认 `~/.local/share`），原有程序文件备份至用户状态目录。默认不下载语音模型。

**GNOME Wayland 用户请在注销前**运行 `~/.local/bin/modern-ime-settings`。如果在「诊断」中看到「保留 GNOME 输入源…」，请先了解[输入源保护](usage.md#登录时使用-fcitx-5)并确认是否保留。保存工作并重新登录，再打开「Modern 输入法」。

移除时，先在设置中还原需要撤销的共享配色，再从 Fcitx 分组中移除 Modern IME。以相同账号和相同 XDG 路径运行 `./tools/uninstall-user.sh`，然后重新登录。脚本保留个人词库、设置和 Fcitx 配置。

## 供发行版选择的本地资源模式

可把语音和词库下载器及相应的界面入口排除在安装包之外。键盘输入、手动添加词条和已配好运行库的本地模型仍可用。下面在临时目录中核对安装内容。

```bash
cmake -S . -B build-local -G Ninja -DCMAKE_INSTALL_PREFIX=/usr \
  -DCMAKE_BUILD_TYPE=Release -DMODERN_IME_ENABLE_DOWNLOADS=OFF
cmake --build build-local --parallel 4
ctest --test-dir build-local --output-on-failure --no-tests=error
stage=$(mktemp -d)
DESTDIR="$stage" cmake --install build-local
test -x "$stage/usr/bin/modern-ime-settings"
test ! -e "$stage/usr/share/modern-ime/install-voice-model.sh"
test ! -e "$stage/usr/share/modern-ime/install-dictionary.sh"
```

仓库的 Debian 配方和用户安装脚本包含下载器，Fedora 配方默认关闭。开启下载器仍需用户主动发起下载。额外资源的来源和条款见[第三方声明](../THIRD_PARTY.md)。

## 改动后的检查

- 调整进程间接口时，一起更新调用方、序列化和拒绝非法输入的测试。输入内容、个人配置、数据库、模型、音频和日志都不应进入仓库。
- 修改主题时，同时检查 X11 自绘窗口、设置里的预览和 Fcitx 经典界面。Qt 侧共享 `src/shared/CandidateThemes.js`。用中英文、不同字号、分数缩放和长候选检查选中、换页和点击。
- 调整听写时，覆盖按下、松开、自动重复、静音、取消、焦点切换、服务重启和设备失联。中间识别文本长度不稳定，仅在最终识别完成后使用离线标点模型。
- 变更翻译后重新生成和检查 `src/settings/i18n/modern-ime_en.ts`。保持标记、换行及 `%1` 等占位符一致。

## 发行前复核

1. 核对 `CMakeLists.txt`、`CITATION.cff`、`data/fcitx5/modernime.conf`、`debian/changelog`、Fedora spec、更新记录和应用元数据。候选版本的上游名如 `0.5.0-rc1`，Debian 中写作 `0.5.0~rc1-1`。
2. 在[持续集成](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml)检查三组发行版和两种架构的构建、安装和移除。Debian 13 amd64 会在不同路径和时区从 `.dsc` 重建并逐字节比较。另一路检查未定义行为、桌面文件、翻译和无下载器构建。
3. 下载同一次运行的 `release-assets`，解压后执行 `sha256sum --strict --check SHA256SUMS`。核对六个安装包、上游源码归档和 Debian 源文件合集。打开 `INSTALL.md`，核对双语说明、包名和安装命令。中英文 README 的第一个 Bash 代码块须保持一致，组装脚本会将它写入安装指南。用干净桌面验证首次启动、输入和退出，再核对用户指南。预览构建没有正式发布签名。
4. 只有推送形如 `v0.5.0-rc1` 的版本标签才会触发自动发布。标签须与包版本一致。工作流通过校验后生成 GitHub 构建证明并创建 Release，带连字符的版本标记为预发布。发布说明开头使用 `INSTALL.md`，其中的包链接指向该标签下的资产。CI 预览包使用同目录文件链接。发布前先确认版本、更新说明、许可证和维护者身份。完成后核对公开下载名、校验值、构建证明和文档链接。

`tools/build-source.sh` 在 Git 检出目录中生成不含 `debian/` 的上游源码归档。它也可用于 RPM 构建。要重建 Debian 包，请使用仓库或解开 `*-debian-sources.tar` 后进入其中的目录，用 `dpkg-source -x` 指定目标发行版的 `.dsc`。源码合集的原始文件名和校验关系须保持不变。
