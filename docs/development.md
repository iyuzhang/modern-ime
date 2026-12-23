# 开发、测试和部署

## 基线环境

当前已验证环境：Ubuntu 24.04 x86_64、KDE Plasma 5.27、X11、Fcitx5 5.1.7、Qt 6.4、libime 1.1、PipeWire 1.0、CMake 3.28 和 GCC 13。

Ubuntu 开发依赖：

```bash
sudo apt update
sudo apt install cmake ninja-build g++ pkg-config catch2 libsqlite3-dev libboost-iostreams-dev \
  dbus-daemon libglib2.0-bin xvfb xauth xdotool desktop-file-utils \
  curl ca-certificates bzip2 dpkg-dev fakeroot file \
  qt6-base-dev qt6-declarative-dev qml6-module-qtquick \
  qml6-module-qtquick-controls qml6-module-qtqml-workerscript \
  qml6-module-qtquick-layouts qml6-module-qtquick-templates \
  qml6-module-qtquick-dialogs qml6-module-qt-labs-folderlistmodel \
  qml6-module-qtquick-window \
  fcitx5 fcitx5-frontend-qt6 \
  libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev \
  libimecore-dev libimepinyin-dev libpipewire-0.3-dev
```

## 构建与最低检查

```bash
cmake -S . -B build-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DMODERN_IME_REQUIRE_X11_TESTS=ON \
  -DMODERN_IME_WARNINGS_AS_ERRORS=ON
cmake --build build-debug --parallel
ctest --test-dir build-debug --output-on-failure

cmake -S . -B build-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DMODERN_IME_REQUIRE_X11_TESTS=ON \
  -DMODERN_IME_WARNINGS_AS_ERRORS=ON
cmake --build build-release --parallel
ctest --test-dir build-release --output-on-failure
git diff --check
```

CTest 当前包含：

- 核心候选、词库和契约单元测试。
- offscreen Qt + 150% 缩放的候选窗 smoke test，覆盖长候选换行、屏幕边缘定位、光标更新时保持滚动位置，以及候选更新后滚动显示键盘高亮项。
- offscreen 设置页 smoke test，覆盖首次安装时没有模型的界面加载，以及可选模型安装器的异步启动和完成状态。
- 数字全零音频策略和候选窗错误提示回归；安装系统包后，offscreen 测试使用无激活目录的私有 D-Bus，禁止意外启动真实桌面服务。
- Xvfb/xcb 候选窗层级和无焦点 smoke test。
- 私有 Xvfb、D-Bus 和 Fcitx 会话中的真实 Qt 客户端端到端测试：覆盖连续组句、整句学习和运行中词库热更新；同一会话还输入 `git status`、`ls, ll`、`React`、`std::vector`、`main`、路径、命令参数和普通拼音，验证命令自动提交后候选窗隐藏、代码结构英文直通、开发词后无空格拼音恢复、`Ctrl+Alt+Space` 临时中文/恢复智能、临时中文禁止 `git` 自动提交、Ctrl 组合键不误切、边界恢复、预编辑按回车提交原文、上屏后回车交给应用、中文标点、中英文间距及显式英文直输。
- 私有 Fcitx 会话中的语音控制回归，覆盖 D-Bus 响应等待期间的键盘处理、快速松开 F8 和旧会话结果隔离。
- 候选窗鼠标回归使用同一私有 Fcitx/Qt 会话，覆盖点击翻页、点击提交、焦点保留，以及按住翻页按钮期间候选页变化后松开。
- 键盘基准测试会检查候选非空，分别测量短拼音、长拼音和加入 10,000 条词条后的长拼音 P95。发行版构建机速度不同，默认报告耗时。CI 设置 `MODERN_IME_ENFORCE_LATENCY=1`，短拼音 P95 超过 20 毫秒或词库刷新超过 5 秒即失败。

`modern-ime-asr-smoke` 需要已安装模型，用于固定音频的离线识别、标点、RTF 和 CER 检查，不属于默认 CTest。示例：

```bash
modern-ime-asr-smoke --wav sample.wav --expected '参考文本' --max-cer 0.15 --json
modern-ime-asr-smoke --wav sample.wav --hotwords ~/.local/share/modern-ime/voice-hotwords.txt --json
```

安装器不会下载样音。可按[离线听写验收步骤](voice.md#开发者验收)取得固定版本的 Google FLEURS 普通话测试集，校验后生成三条样音，验证两款普通话模型、运行库、断网修复和虚拟麦克风。省略 `--model-dir` 时使用 WenetSpeech Large。

实时候选不得调用离线标点模型。流式识别的中间假设可能过短或形状不稳定，CT-Transformer/ONNX Runtime 会拒绝部分输入；只在 Stop 最终化阶段对完整文本调用标点，并保留异常降级到原始文本的保护。修改该链路时应确认 `punctuation_failures` 诊断字段不会伴随 worker 重启。

测试应使用有明确许可的公开语料或经参与者授权的录音；运行时不会保存麦克风音频。推广前的语音发布门槛应包含：首句不丢、短词/长句、流式与最终标点、静音、背景噪声、蓝牙重连、连续 100 次会话、CER 和 RTF。

## 供发行版选择的本地资源模式

打包时设置 `-DMODERN_IME_ENABLE_DOWNLOADS=OFF`，即可省去语音和词库下载脚本及相应的界面入口。键盘输入、手动添加词库和已提供配套运行库的本地模型仍可使用。安装到临时目录后可核对产物。

```bash
cmake -S . -B build-local -G Ninja -DCMAKE_INSTALL_PREFIX=/usr \
  -DCMAKE_BUILD_TYPE=Release -DMODERN_IME_ENABLE_DOWNLOADS=OFF
cmake --build build-local --parallel 4
ctest --test-dir build-local --output-on-failure
stage=$(mktemp -d)
DESTDIR="$stage" cmake --install build-local
test -x "$stage/usr/bin/modern-ime-settings"
test ! -e "$stage/usr/share/modern-ime/install-voice-model.sh"
test ! -e "$stage/usr/share/modern-ime/install-dictionary.sh"
```

仓库的 Debian 包和 `tools/install-user.sh` 包含下载器。[Fedora 示例](../packaging/fedora/README.md)默认关闭。无论哪种构建，配置、编译和常规测试都无需下载模型、录音和外部词库。

## 安装

### 构建 Debian 安装包

面向普通用户的安装包使用 CPack 生成：

```bash
./tools/build-deb.sh
sudo apt install ./dist/modern-ime_0.4.0_amd64.deb
```

构建脚本使用 `/usr` 前缀，运行 Release 构建和完整 CTest，再由 `dpkg-shlibdeps` 自动补充二进制库依赖。包内包含 Fcitx ABI 插件、输入法元数据、D-Bus 激活文件、systemd 用户服务、设置程序和可选模型下载器，但不包含语音模型。安装后的程序路径和服务文件不得混用 `~/.local` 路径。

升级后可以重新登录桌面。需要在当前会话加载新版时，先运行 `systemctl --user restart modern-ime-service.service modern-ime-ui.service`，再用 `fcitx5-remote -e` 请求旧 Fcitx 退出。确认旧进程结束后运行 `fcitx5 -d`，并检查 `/proc/<fcitx-pid>/maps` 指向新版插件文件。

在 Ubuntu 24.04 的 X11 会话中，`fcitx5 -d --replace` 可能让已经打开的 Firefox Snap 失去输入法连接，`Ctrl+Space` 也会失效。按先退出、再启动的顺序重启 Fcitx，可以让受影响的 Firefox 重新建立输入上下文。

包安装脚本只全局启用用户服务，不会以 root 身份修改任意用户的 Fcitx profile 或个人数据。用户从应用菜单打开设置后，点击“启用 Modern IME”把输入法加入当前 Fcitx 组。离线模型由用户在“语音”页明确点击后下载到自己的 XDG 数据目录。

从旧源码安装迁移时，先安装 `.deb`，再在每个曾做过源码安装的账号下运行 `./tools/uninstall-user.sh`。检测到 `.deb` 后，脚本仅清理旧的用户安装文件，包括可能被终端优先找到的 `~/.local/bin/modern-ime-settings`。重新登录桌面后可用 `command -v modern-ime-settings` 检查终端解析路径。原有 Fcitx profile、个人配置、词库、模型和部署备份保留。

### 源码用户安装

```bash
./tools/install-user.sh build-release
```

脚本会重新构建和测试、备份现有部署文件，并安装用户程序和 systemd user service。语音模型默认不下载；用户可在设置页按需下载，也可设置 `MODERN_IME_INSTALL_MODEL=1`，让安装脚本同时下载经过 SHA-256 校验的 sherpa-onnx 2.0.4、WenetSpeech Large、Silero VAD 和中英标点模型。模型布局由各目录的 `model.json` 声明并限制为目录内文件，避免在 worker 中继续硬编码文件名。

安装脚本还会把设置程序的桌面启动器改写为当前用户前缀下的绝对路径并刷新桌面应用数据库；不要把它退回为依赖图形会话 `PATH` 的裸 `Exec=modern-ime-settings`。部署后可用 `desktop-file-validate ~/.local/share/applications/modern-ime-settings.desktop` 和 `QT_QPA_PLATFORM=offscreen timeout 3 modern-ime-settings` 做无窗口启动检查（后者预期由 `timeout` 结束）。

源码脚本需要 `sudo -n` 把 `libmodernime.so` 和 `libmodernimeui.so` 写入 Fcitx 系统 ABI 目录，运行前先执行 `sudo -v`。这两个路径也由 Debian 包管理。脚本会在构建和部署前检查包状态，已安装或解包时会退出。切换到源码部署需要先用 apt 移除包。

常用运行态检查：

```bash
systemctl --user status modern-ime-service.service modern-ime-ui.service
gdbus call --session \
  --dest org.modernime.Service1 \
  --object-path /org/modernime/Service1 \
  --method org.modernime.Service1.Diagnostics
journalctl --user -u modern-ime-service.service -u modern-ime-ui.service -b
```

改动引擎后必须重新安装系统 ABI 目录中的插件并重启 Fcitx；只改候选 UI 或 Service 时只需安装对应用户程序并重启相应 user service。

## 发布预览版本

1. 同步更新 `CMakeLists.txt`、`data/fcitx5/` 下两个插件的版本号、双语首页的下载链接和安装命令、上面的安装示例和[变更日志](../CHANGELOG.md)。版本号需要与已经分发或安装过的包区分。
2. 在基线桌面实测首次启用、拼音候选、混合输入、设置页和可选语音下载，并记录测试环境和结果。
3. 给通过验证的提交打 `v<版本号>` tag。GitHub Actions 会校验 tag 与包版本一致，再构建、测试并验证安装。等待该 tag 的两个任务全部通过。
4. 从该次运行下载 `modern-ime-ubuntu-24.04-amd64` 产物。将 `.deb` 和 `SHA256SUMS` 上传到 GitHub Release，按变更日志填写说明，并标记为 pre-release。

## 候选窗主题

- `ConfigSnapshot::theme` 是持久化主题字段；有效值为 `midnight`、`aurora`、`cloud`、`ink`、`starlight`、`sakura`、`matcha`、`lavender`、`peach-soda`、`moon-rabbit`、`mint-cat`、`berry-bear`。缺失或未知值回落到 `midnight`，以保持旧配置的原有外观。
- 设置页将主题和 `font_size`、`corner_radius`、`opacity` 通过 `UpdateConfig` 保存。Service 发出 `ConfigChanged` 后，候选窗的 `CandidateController::ApplyConfig` 立即更新外观；候选窗启动时通过 `GetConfig` 读取当前配置。
- `CandidateWindow.qml` 定义候选窗实际色板；`SettingsWindow.qml` 定义选择卡的预览色板。新增主题时，两处色值必须同步，并在 `CandidateTheme`、序列化/解析和主题单元测试中加入该主题。
- 字号会影响候选窗宽度和高度计算。修改文字尺寸、内边距或候选结构后，运行 offscreen 与 xcb 候选窗 smoke test。
- `starlight`、`moon-rabbit`、`mint-cat`、`berry-bear` 是大图标主题，分别使用 `anime-mascot.png`、`lunar-rabbit-mascot.png`、`mint-cat-mascot.png`、`strawberry-bear-mascot.png`。这些资源均以 `themes/<name>` 别名同时加入候选窗与设置页的 QRC；候选窗为角色预留 120 px 宽度，并将角色画布向背景框上方扩展 66 px，图标本身保留 4 px 顶部安全边距。星愿少女、月兔少女和莓果小熊使用轻摆，薄荷猫咪使用探头；语音“聆听中”统一播放呼吸缩放。
- 所有大图标素材均为项目生成的原创角色插画；本地保存的是经背景移除后的最终 PNG，不依赖第三方主题角色或在线资源。

## 调试守则

- 不向真实桌面的候选 UI 注入测试快照，也不向用户正在输入的应用注入按键；使用私有 D-Bus 和 Xvfb。
- 部署前保留当前二进制与 Fcitx profile，避免用旧构建覆盖源码基线。
- 模型、运行时、用户配置、数据库、音频和日志不得提交到仓库。
- 修改 D-Bus contract 时同步修改序列化测试和调用方。
- 修改候选窗口定位、层级或大小时，同时运行 offscreen 和 xcb smoke test。
- 修改 F8 状态机时覆盖 press、真实 release、自动重复、取消、焦点切换和服务重启。
