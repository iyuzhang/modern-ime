# 离线听写

听写是可选功能。只用键盘时，无需下载模型或选择麦克风。当前下载器适用于 Linux x86_64。

## 第一次使用

1. 打开 **Modern 输入法 → 语音**，先查看下方[来源与许可](#来源与许可)，确认第三方模型适用于你的用途。
2. 点击 **下载离线语音模型** 并确认。首次从 GitHub 下载约 207 MB，安装后约 277 MB。建议预留 600 MB，供解压和修复使用。
3. 选择普通话识别模型和一个麦克风。回到已启用 Modern IME 的普通文本框，按住 `F8` 说话，松开后自动提交。松开前按 `Esc` 可放弃这次输入。

想先检查文字再提交，可以在「语音」页改用 **按键切换**，关闭「焦点未变化时自动提交」。按一次 `F8` 开始，再按一次结束。看到结果后按 `Enter` 确认，或按 `Esc` 放弃。快捷键可在设置中修改。

**停用听写** 时，在「语音」页点击 **取消选择**。重新启用时可再次选择麦克风。

## 设备与隐私

- Ubuntu 24.04 上需要运行 PipeWire、WirePlumber 和 PipeWire 的 PulseAudio 兼容服务。设置页用 `pulseaudio-utils` 提供的 `pactl` 枚举设备，采集使用 PipeWire。
- 仅使用所选设备，忽略名称以 `.monitor` 结尾的输出监听源。设备断开时终止本次听写。重新连接后，必要时点击「刷新设备」并重新选择。
- 模型和设备就绪时，语音进程会预热模型并保留暂停的音频流。暂停期间不接收采样。X11 上为兼容按键自动重复，松开热键后约 180 毫秒确认结束。
- 听写在本机完成。输入法用内存缓冲处理音频，不保存录音文件。停止采集后，识别器在计算时补入 200 毫秒静音以处理句尾，随后才恢复标点。
- 失去焦点会取消原会话。应用将输入框标记为密码或敏感内容时，语音快捷键不会启动听写。请勿在未正确标记的敏感输入框中使用听写。
- 转写事件定向发送给当前输入法和候选窗。语音服务和识别进程的结果缓存保留约 30 秒，手动确认时的候选文字可继续显示。文字提交后由目标应用处理。

## 来源与许可

下载地址和固定的 SHA-256 摘要见[安装脚本](../tools/install-voice-model.sh)。下表区分代码与模型权重，便于在使用或打包前查证。

| 组件 | 下载与来源 | 许可信息 |
| --- | --- | --- |
| 识别运行时 | [sherpa-onnx 1.13.2](https://github.com/k2-fsa/sherpa-onnx/releases/tag/v1.13.2)，Linux x64 共享库 | [sherpa-onnx 代码](https://github.com/k2-fsa/sherpa-onnx/blob/v1.13.2/LICENSE)采用 Apache-2.0，随附的 [ONNX Runtime](https://github.com/microsoft/onnxruntime/blob/main/LICENSE) 采用 MIT。 |
| 普通话语音识别 | [Zipformer 中文流式模型，2025-06-30 INT8](https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models) | [原权重页面](https://huggingface.co/yuekai/icefall-asr-multi-zh-hans-zipformer-large)要求登录并接受条件才能访问内容。公开信息尚不足以确认权重的具体授权范围，清单标记为 `REVIEW_REQUIRED`。 |
| 语音活动检测 | [silero_vad.onnx](https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models) | [Silero VAD 上游](https://github.com/snakers4/silero-vad/blob/master/LICENSE)采用 MIT。 |
| 中英文标点 | [CT-Transformer，2024-04-12 INT8](https://github.com/k2-fsa/sherpa-onnx/releases/tag/punctuation-models) | [原模型页](https://www.modelscope.cn/models/iic/punc_ct-transformer_zh-cn-common-vocab272727-pytorch/summary)的[模型元数据](https://www.modelscope.cn/api/v1/models/iic/punc_ct-transformer_zh-cn-common-vocab272727-pytorch)标注 Apache License 2.0。 |

**发布者注意**　安装包不包含这些模型与运行时。下载和校验成功只能确认拿到了指定文件。计划商用、镜像、二次打包或分发模型及样音前，请核实对应版本和文件的授权，尤其是普通话权重。

## 校验、修复与排障

安装器需要 Bash、curl、CA 证书、tar、bzip2、coreutils、diffutils 和 util-linux。文件写入 `${XDG_DATA_HOME:-$HOME/.local/share}/modern-ime` 下的 `models/` 和 `runtime/`。以普通用户身份操作。

选择 **校验与修复** 会对运行库、权重和词表重新计算摘要。文件完好时可离线重建清单，仅下载缺失或损坏的组件。所有组件校验通过后才替换，旧文件保存在数据目录的 `.voice-previous.*` 子目录。修复前请为备份留足空间。

| 遇到的情况 | 处理方法 |
| --- | --- |
| 按键没有反应 | 确认当前输入法是 Modern IME，焦点在普通文本框。检查语音快捷键是否与桌面或应用冲突。 |
| 找不到麦克风，或提示 `AudioDeviceMissing` | 在系统声音设置中选择输入设备，检查 `pactl list short sources` 能否列出它。若使用蓝牙耳机，确认当前配置支持麦克风。 |
| `AudioStreamSilent` | 设备持续送出全零采样。输入法会在约 500 毫秒后重连一次。检查硬件静音、设备权限或蓝牙连接。 |
| `EmptySpeech` 或 `RecognizerNoResult` | 未检测到有效语音或未得到可提交的文字。检查输入音量，等到显示聆听状态后再试。 |
| `AudioBufferOverrun` 或 `RecognizerTooSlow` | 检查系统负载，待模型预热后重试。 |
| `ModelMissing`、`ModelCorrupt`、`ModelLoadFailed` 或缺少句内标点 | 确认所选模型已安装，并执行「校验与修复」。标点模型不可用时仍会提交识别文字和基本句末标点。 |
| 安装中断 | 检查 GitHub 连接、磁盘空间和目录权限后重试。命令行退出码 2 表示架构不支持，3 表示安装锁冲突，4 表示校验失败，5 表示本地写入或解压失败，6 表示下载失败。 |

反馈问题时请提供系统版本、输入模式、错误码和脱敏后的复现步骤。避免上传个人录音、热词文件、转写正文或包含用户名的路径。

## 开发者验收

按[开发指南](development.md)构建 `build-release`。以下命令从仓库根目录执行。第一组使用私有会话和模拟语音服务，验证取消、快速松键、超时、服务重启和跨窗口的旧结果隔离，无需模型或真实麦克风。

```bash
ctest --test-dir build-release --output-on-failure -R 'modern-ime-(fcitx-voice-session|service-voice)-smoke'
```

第二组使用官方模型附带的样音。首次运行安装脚本需要联网，请先确认上游使用条件。下面将数据放在独立的构建子目录。已安装组件时，可跳过 `export` 和安装脚本，沿用已有数据。

```bash
(
  set -eu
  export XDG_DATA_HOME="$PWD/build-release/voice-test-data"
  ./tools/install-voice-model.sh
  data="${XDG_DATA_HOME:-$HOME/.local/share}/modern-ime"
  ./build-release/modern-ime-asr-smoke --json --max-cer 0 \
    --expected '对我做了介绍啊那么我想说的是呢大家如果对我的研究感兴趣呢'
  ./tests/integration/run_voice_installer_smoke.sh "$data"
  ./tests/integration/run_voice_worker_smoke.sh ./build-release/modern-ime-voice-worker "$data" 3
)
```

- `modern-ime-asr-smoke` 默认读取 `test_wavs/0.wav`，与[上游公开解码结果](https://github.com/k2-fsa/sherpa/blob/master/docs/source/onnx/pretrained_models/online-transducer/code-zipformer/sherpa-onnx-streaming-zipformer-zh-int8-2025-06-30.txt)对照。CER 比较归一化后的文字。RTF 为解码耗时除以音频时长，模型加载和标点耗时另计。自行指定 `--wav` 时需使用 8–192 kHz 单声道 PCM16 WAV。JSON 包含路径和识别正文，请保留在本地。
- 两个脚本都需要 `bubblewrap` 和可用的用户命名空间。它们只读挂载指定的语音组件，在独立临时文件系统运行，不接入主机网络、声音设备或桌面总线。安装器测试复制一份组件，模拟校验失败、写入失败、断网、取消、并发和回滚。
- 识别进程测试还需要 `dbus-daemon`、`pipewire-bin`、`wireplumber`、`python3-dbus` 和 `python3-gi`。验证环境为 Ubuntu 24.04、PipeWire 1.0.5、WirePlumber 0.4.17。将最后的 `3` 改为 `100` 可循环三条不同采样率的样音，检查预览、句尾、暂停、断连和会话隔离，并输出启动与最终处理耗时的 P95 及按轮采样的常驻内存。

单条样音的 CER 和重复会话的通过数只能用于回归检查。不同口音、真实噪声、麦克风权限和蓝牙切换仍需在获得授权后单独验证。
