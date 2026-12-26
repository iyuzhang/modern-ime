# 离线听写

只用键盘时，无需模型或麦克风。听写支持 Linux x86_64 和 ARM64，可以从 Hugging Face 和 GitHub 下载组件，也可以[从另一台电脑离线导入](#目标电脑无法访问下载站)。安装完成后，断网也能听写。

## 第一次使用

1. 打开 **Modern IME 设置 → 语音**，在「识别模型」中选择一个版本。先阅读[来源与许可](#来源与许可)，再点 **下载模型** 并确认。安装期间可继续打字。
2. 若页面显示 **使用此模型**，点它切换到刚下载的版本。展开列表浏览或下载第二个模型不会改变当前选择。再选一个麦克风。
3. 在已启用 Modern IME 的普通文本框中按住 `F8`，看到「聆听中」后说话，默认松开后自动提交。松开前按 `Esc` 可放弃这次输入。

很短的词可能等松开按键后才显示。看到「聆听中」即可说话，说完再松开，无需等待文字预览。

想在设置里验证，可以点 **去试打区听写**。如果还没启用输入法，先点 **去启用输入法**，跟随概览页的提示操作。打开示例不会开始录音。按住听写键，试着说「今天跑了三点五公里」。默认设置会把距离写作 `3.5公里`，按 `Ctrl+L` 可清空试打区。

| 版本 | 适用场景 | 首次下载 | 已装另一版本时追加下载 |
| --- | --- | ---: | ---: |
| 普通话大模型（默认） | 优先考虑普通话识别准确率 | 约 250 MB | 约 170 MB |
| 普通话轻量版 | 内存或网络流量有限 | 约 121 MB | 约 42 MB |

两款模型共用运行库、语音活动检测和标点组件。首次安装建议预留 500 MB 空间。若只需要一种，安装其中一个即可。两款均以普通话为主，专有名词、数字和夹杂的英语需要校对。

有拼音还没选好时，按 `F8` 会保留当前候选。选词或取消后再按住 `F8`。开启自动提交后，连续听写时等看到「聆听中」再说下一句。如果上一句还在整理，按住 `F8` 直到上一句上屏，才会开始下一次录音。提前松开不会补录。

自动提交时，松开后可以接着打拼音。例如，说完「今天跑了三点五公里」，松开听写键，再输入 `nihao` 并按空格。如果还在整理上一句，选好的「你好」会先等在输入法里，语音先上屏。此时退格可修改刚选的文字。等文字上屏后再移动光标。识别失败时，同一输入框中已经选好的词仍会提交。切换输入框会取消还没上屏的内容。

### 先校对再提交

在 **语音 → 听写快捷键** 中关闭 **自动提交听写结果**。两种操作分别记住选择。

| 操作 | 开始和结束 | 默认行为 |
| --- | --- | --- |
| 按住说话 | 按住 `F8` 开始，松开结束 | 自动提交 |
| 按键切换 | 按一次 `F8` 开始，再按一次结束 | 等待校对 |

- 看到「识别完成」后，从句首开始核对。长句按 `Page Down`、`Page Up` 翻阅。如果改过候选翻页键，按面板提示操作。
- 在任一页按 `Enter` 提交整段，或按 `Esc` 放弃。想改个别字，可以提交后在原应用中修改。切换输入框会放弃尚未确认的听写。
- 结果出来前按 `Enter` 不会提前确认。校对时再次按 `F8` 仍会保留当前结果，麦克风保持关闭。

### 日期与数字

在 **语音 → 日期与数字** 中可以开关自动整理，下一次听写生效。默认开启时，听写结束后会把「五月一日下午三点半，徒步三点五公里」写作「5月1日下午3:30，徒步3.5公里」，把「百分之三点五」写作「3.5%」。说话时的预览保持原样。没有明确上下文的「三点半」和「一百二公里」等表达会保留汉字。需要逐字记录、核对金额或账号时，建议关闭自动整理并启用手动确认。

### 停用听写

在「语音」页点击 **取消选择**。未选择麦克风时，`F8` 仍交给当前应用。若已选设备断开，听写时会提示检查麦克风。重新启用时可再次选择麦克风。

## 目标电脑无法访问下载站

可以在另一台联网的 Linux 电脑上准备文件夹。两台电脑使用同一版本的安装脚本。先在目标电脑上用 `uname -m` 确认架构，常见结果为 `x86_64` 或 `aarch64`。

1. 在联网电脑上，从同一版本的源码目录运行下面的命令。示例为 x86_64 电脑准备普通话轻量版。普通话大模型用 `large`，ARM64 电脑用 `aarch64`。如果联网电脑已经安装本版 deb 包，也可使用 `/usr/share/modern-ime/install-voice-model.sh`。

   ```bash
   ./tools/install-voice-model.sh small --prepare "$HOME/ModernIME-Voice" x86_64
   ```

   目标文件夹必须是新路径。安装脚本会下载、校验并解压所选组件，不会写入联网电脑的输入法数据目录。只需拷贝刚生成的文件夹。不要复制整个用户数据目录，里面可能含有个人词条。

2. 将文件夹带到目标电脑。打开 **设置 → 语音**，选择对应版本，点 **离线导入**，选取含有 `models` 和 `runtime` 的那一层文件夹。等到显示「已安装」后，按需点击 **使用此模型**。导入只读取指定文件，按目标电脑上的固定摘要校验，缺失或不匹配时不会联网补齐。

   也可以在目标电脑上运行命令。以下示例假定已安装本版 deb 包，且文件夹已复制到主目录。

   ```bash
   /usr/share/modern-ime/install-voice-model.sh small --from-dir "$HOME/ModernIME-Voice"
   ```

3. 如果从命令行安装时设置窗口已打开，重新打开「语音」页，确认当前模型和麦克风。第一次听写前可以先断开网络，检查 `F8` 能否在普通文本框中输入中文。

没有内置安装器的发行版构建不会显示下载或离线导入按钮。此时请参考发行版提供的本地模型安装说明。

## 设备与隐私

- Ubuntu 24.04 上需要运行 PipeWire、WirePlumber 和 PipeWire 的 PulseAudio 兼容服务。设置页用 `pulseaudio-utils` 提供的 `pactl` 枚举设备，采集使用 PipeWire。
- 仅使用所选设备，忽略名称以 `.monitor` 结尾的输出监听源。设备断开时终止本次听写。重新连接后，必要时点击「刷新设备」并重新选择。
- 语音进程可提前加载模型。开始听写时才连接麦克风，停止或取消采集后立即释放，等待校对时也不占用麦克风。按住说话时，松开热键后会保留约 120 毫秒的采集时间，用于分辨松手和按键自动重复。松手前按取消键（默认 Esc）可以放弃本次听写。
- 听写在本机完成。输入法用内存缓冲处理音频，不保存录音文件。停止采集后，识别器用 500 毫秒长的全零采样处理句尾，再恢复标点。这一步只消耗推理时间，不延长录音。若标点模型遗漏或改写了正文，程序会保留完整识别结果并只补句末标点。
- 失去焦点会取消原会话。应用将输入框标记为密码或敏感内容时，语音快捷键不会启动听写。请勿在未正确标记的敏感输入框中使用听写。
- 转写事件定向发送给当前输入法和候选窗。语音服务和识别进程的结果缓存保留约 30 秒，手动确认时的候选文字可继续显示。文字提交后由目标应用处理。

## 来源与许可

下载地址和固定的 SHA-256 摘要见[安装脚本](../tools/install-voice-model.sh)。下表区分代码与模型权重，便于在使用或打包前查证。

| 组件 | 下载与来源 | 许可信息 |
| --- | --- | --- |
| 识别运行时 | [sherpa-onnx 2.0.4](https://github.com/k2-fsa/sherpa-onnx/releases/tag/v2.0.4)，Linux x64 / aarch64 共享库（无 TTS） | [sherpa-onnx 代码](https://github.com/k2-fsa/sherpa-onnx/blob/v2.0.4/LICENSE)采用 Apache-2.0，随附的 [ONNX Runtime](https://github.com/microsoft/onnxruntime/blob/main/LICENSE) 采用 MIT。 |
| 普通话识别 | k2-fsa 的 WenetSpeech 流式 Zipformer [Large](https://huggingface.co/k2-fsa/icefall-asr-zipformer-wenetspeech-streaming-large/tree/1fceb9230a3d8e25103a7952db4cdb0b3eb7f988) 和 [Small](https://huggingface.co/k2-fsa/icefall-asr-zipformer-wenetspeech-streaming-small/tree/26e0e0501af3b8b32da2e2a600ae350e114111d2) | 两份模型卡均标注 Apache-2.0。[训练语料](https://wenet-e2e.github.io/WenetSpeech/#license)有独立使用条款。 |
| 语音活动检测 | [silero_vad.onnx](https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models) | [Silero VAD 上游](https://github.com/snakers4/silero-vad/blob/master/LICENSE)采用 MIT。 |
| 中英文标点 | [CT-Transformer，2024-04-12 INT8](https://github.com/k2-fsa/sherpa-onnx/releases/tag/punctuation-models) | [原模型页](https://www.modelscope.cn/models/iic/punc_ct-transformer_zh-cn-common-vocab272727-pytorch/summary)的[模型元数据](https://www.modelscope.cn/api/v1/models/iic/punc_ct-transformer_zh-cn-common-vocab272727-pytorch)标注 Apache License 2.0。 |

**发布者注意**　安装包不包含这些模型与运行时。下载和校验成功只能确认拿到了指定文件。计划商用、镜像、二次打包或分发模型及样音前，请核实对应版本和文件的授权。

## 校验、修复与排障

安装器需要 Bash、curl、CA 证书、tar、bzip2、coreutils、diffutils 和 util-linux。文件写入 `${XDG_DATA_HOME:-$HOME/.local/share}/modern-ime` 下的 `models/` 和 `runtime/`。以普通用户身份操作。

选择 **校验与修复** 会对运行库、权重和词表重新计算摘要。文件完好时可离线重建清单，仅下载缺失或损坏的组件。所有组件校验通过后才替换，旧文件保存在数据目录的 `.voice-previous.*` 子目录。修复前请为备份留足空间。

| 遇到的情况 | 处理方法 |
| --- | --- |
| 按键没有反应 | 确认当前输入法是 Modern IME，焦点在普通文本框。检查语音快捷键是否与桌面或应用冲突。 |
| 找不到麦克风，或提示 `AudioDeviceMissing` | 在系统声音设置中选择输入设备，检查 `pactl list short sources` 能否列出它。若使用蓝牙耳机，确认当前配置支持麦克风。 |
| `AudioStreamSilent` | 设备持续送出全零采样。保持听写时，约 2.5 秒后会重连一次。再次持续 2.5 秒后停止听写。请检查静音开关、设备权限或蓝牙连接。 |
| `EmptySpeech` 或 `RecognizerNoResult` | 未检测到有效语音或未得到可提交的文字。检查输入音量，等到显示聆听状态后再试。 |
| `AudioBufferOverrun` 或 `RecognizerTooSlow` | 检查系统负载，待模型预热后重试。 |
| `ModelMissing`、`ModelCorrupt`、`ModelLoadFailed` 或缺少句内标点 | 确认所选模型已安装，并执行「校验与修复」。标点模型不可用时仍会提交识别文字和基本句末标点。 |
| 安装中断 | 检查 GitHub、Hugging Face 连接、磁盘空间和目录权限后重试。命令行退出码 2 表示架构不支持，3 表示安装锁冲突，4 表示校验失败，5 表示本地写入或解压失败，6 表示下载失败。 |

反馈问题时请提供系统版本、输入模式、错误码和脱敏后的复现步骤。避免上传个人录音、热词文件、转写正文或包含用户名的路径。

## 开发者验收

按[开发指南](development.md)构建 `build-release`。以下命令从仓库根目录执行。第一组使用私有会话和模拟语音服务，验证取消、快速松键、超时、服务重启和跨窗口的旧结果隔离，无需模型或真实麦克风。

```bash
ctest --test-dir build-release --output-on-failure -R 'modern-ime-(fcitx-voice-session|service-voice)-smoke'
```

第二组使用公开许可的 [Google FLEURS 普通话测试集](https://huggingface.co/datasets/google/fleurs/tree/70bb2e84b976b7e960aa89f1c648e09c59f894dd/data/cmn_hans_cn)（Conneau 等，2022，[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)）。先阅读各组件的使用条款。下载的测试集约 526 MB，核对原始转写文件和录音归档的 SHA-256 后，按录音编号读取参考文字，只转换三条录音到单声道 PCM16，其中一条降采样到 8 kHz。应用和安装器均不下载样音。

```bash
(
  set -eu
  lab=$(mktemp -d "$PWD/build-release/voice-test.XXXXXXXX")
  export XDG_DATA_HOME="$lab/data"
  data="$XDG_DATA_HOME/modern-ime"
  ./tools/install-voice-model.sh large
  ./tools/install-voice-model.sh small
  source_url='https://huggingface.co/datasets/google/fleurs/resolve/70bb2e84b976b7e960aa89f1c648e09c59f894dd/data/cmn_hans_cn'
  curl -q -fL --proto '=https' --proto-redir '=https' -o "$lab/test.tsv" "$source_url/test.tsv"
  printf '%s  %s\n' 5734461648f816181d7dab5fc79204b18c4b9bc2cd5138225b25c72d18385d21 "$lab/test.tsv" | sha256sum -c -
  expected=$(awk -F '\t' '$2 == "5479411876618006152.wav" {print $3}' "$lab/test.tsv")
  test -n "$expected"
  curl -q -fL --proto '=https' --proto-redir '=https' -o "$lab/test.tar.gz" "$source_url/audio/test.tar.gz"
  python3 tests/integration/prepare_voice_samples.py "$lab/test.tar.gz" "$lab/samples"
  ./tests/integration/run_voice_installer_smoke.sh "$data"
  for model in large small; do
    ./build-release/modern-ime-asr-smoke --model-dir "$data/models/wenetspeech-zipformer-$model" \
      --wav "$lab/samples/internet.wav" --json --max-cer 0 \
      --expected "$expected"
    ./tests/integration/run_voice_worker_smoke.sh ./build-release/modern-ime-voice-worker \
      "$data" "$lab/samples" 3 "$model"
  done
)
```

- `modern-ime-asr-smoke` 需要 `--wav`，支持 8–192 kHz 的单声道 PCM16。`--max-cer` 和 JSON 中的 `cer` 比较归一化后的原始识别结果 `raw_text` 与参考文字。`text` 是通过完整性检查后的标点结果，`punctuation_fallback` 表示标点输出是否未通过检查，`formatted_text` 展示启用自动整理时的结果。RTF 为解码耗时除以音频时长，模型加载和标点耗时另计。JSON 包含路径和识别正文，请保留在本地。
- 两个脚本都需要 `bubblewrap` 和可用的用户命名空间。它们只读挂载指定的语音组件，在独立临时文件系统运行，不接入主机网络、声音设备或桌面总线。安装器测试复制一份组件，模拟离线导入、校验失败、写入失败、断网、取消、并发和回滚。
- 识别进程测试还需要 `dbus-daemon`、`pipewire-bin`、`wireplumber`、`python3-dbus` 和 `python3-gi`。验证环境为 Ubuntu 24.04、PipeWire 1.0.5、WirePlumber 0.4.17。测试从 PipeWire 查询录音连接，核对听写时存在、预热及结束后消失。将轮数 `3` 改为 `100` 可循环三条不同采样率的样音，检查预览、句尾、暂停、断连和会话隔离，并输出启动与最终处理耗时的 P95 及按轮采样的常驻内存。

单条样音的 CER 和重复会话的通过数只能用于回归检查。不同口音、真实噪声、麦克风权限和蓝牙切换仍需在获得授权后单独验证。

### 用公开普通话录音复测字错率

只想验证安装时，可直接使用上面的三段样音。要评估模型，在同一个版本上使用 [FLEURS 普通话语料](https://huggingface.co/datasets/google/fleurs)（Conneau 等，2022，[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)）。评测工具不联网，不使用个人热词，也不访问麦克风。下面的命令单独下载固定版本的音频和参考稿。请先在测试账号中安装所测模型并完成[开发构建](development.md)。

```bash
(
  set -eu
  split=test
  lab=$(mktemp -d "$PWD/build-release/fleurs.XXXXXXXX")
  data="${XDG_DATA_HOME:-$HOME/.local/share}/modern-ime"
  source_url='https://huggingface.co/datasets/google/fleurs/resolve/70bb2e84b976b7e960aa89f1c648e09c59f894dd/data/cmn_hans_cn'
  curl -q -fL --proto '=https' --proto-redir '=https' -o "$lab/$split.tar.gz" "$source_url/audio/$split.tar.gz"
  curl -q -fL --proto '=https' --proto-redir '=https' -o "$lab/$split.tsv" "$source_url/$split.tsv"
  TMPDIR="$lab" python3 -B tests/integration/evaluate_fleurs.py "$lab/$split.tar.gz" "$lab/$split.tsv" \
    --split "$split" --paired \
    --binary ./build-release/modern-ime-asr-smoke \
    --model-dir "$data/models/wenetspeech-zipformer-small" \
    --model-dir "$data/models/wenetspeech-zipformer-large"
)
```

默认 `split=test` 运行 945 段录音，预留约 1 GB。改为 `split=train` 可复测另外 3,246 段，预留约 4 GB。这里的 `train` 是数据集的分组名，脚本只做识别和评分。只测一种模型时，去掉 `--paired`，保留对应的 `--model-dir` 参数。工具先校验两份文件的 SHA-256，在临时目录将录音转成单声道 16 kHz PCM16，结束后删除转换出的音频。下载的两份文件留在 `build-release/fleurs.*`。每个模型只加载一次，每段录音使用独立识别流。与桌面听写一样，解码前只保留开头最多 200 毫秒连续的全零采样。从第一个非零样本起，保留全部声音和停顿。底层工具的 `--json` 配合多个 `--wav` 会按输入顺序逐行输出识别正文，评测脚本只打印进度和统计结果。

每个模型输出一行 JSON，按全体、参考稿仅含常用汉字区间（U+4E00 至 U+9FFF）和其余录音分组。参考稿来自所选 TSV 文件的第三列。双方均做 Unicode NFKC 规范化和大小写折叠，去掉空白、标点和符号。先分别累计每段录音的替换、插入和删除次数，再除以参考字符总数。空识别按整段删除计入。`raw_cer_percent` 使用原始识别，`formatted_cer_percent` 使用标点处理和数字整理后的文本。中文数词和阿拉伯数字仍按实际字符比较。

同一句话可能有多人朗读。`--paired` 额外输出一行 JSON，按 TSV 第一列的句子编号配对，将同一句的全部录音一起重采样 10,000 次。报告的 95% 区间取重采样结果的第 2.5 和第 97.5 百分位。`formatted_improvement_pp` 是第一个模型的整理后字错率减去第二个模型的整理后字错率，单位为百分点。

以下是 0.5.0 候选版在 Linux x86_64 上的实测。字错率越低越好。两组录音中，Large 的整体字错率都较低。下表最后一列比较两款模型整理后的结果，括号内为配对重采样的 95% 区间，单位为百分点。

| 分组 | 句子 / 录音 / 参考字符 | Small 原始 → 整理后 | Large 原始 → 整理后 | Large 降低的百分点 |
| --- | ---: | ---: | ---: | ---: |
| `test` | 349 / 945 / 35,655 | 14.32% → 13.49% | 12.48% → 11.62% | 1.87（1.53 至 2.20） |
| `train` | 1,500 / 3,246 / 120,712 | 16.31% → 15.21% | 13.98% → 12.84% | 2.37（2.18 至 2.56） |

参考稿里的数字、外文和专名会影响结果。例如「三」和 `3` 会计为一次替换。下面把仅含汉字的参考稿单独列出，可以看到数字整理对不同录音的影响。

| 参考稿 | 录音数 | Small 原始 → 整理后 | Large 原始 → 整理后 |
| --- | ---: | ---: | ---: |
| `test` 仅汉字 | 654 | 6.81% → 6.81% | 5.01% → 5.01% |
| `test` 其余 | 291 | 26.75% → 24.53% | 24.85% → 22.56% |
| `train` 仅汉字 | 2,150 | 7.68% → 7.74% | 5.26% → 5.31% |
| `train` 其余 | 1,096 | 29.28% → 26.44% | 27.09% → 24.15% |

整理后的整体字错率下降，`train` 仅汉字组的字错率略有上升。日常使用中遇到版本号、金额或姓名，建议[先校对再提交](#先校对再提交)。

开发时用 `test` 组排查数字整理和开头静音问题，用 `train` 组复测。两组结果都只描述这批公开朗读录音，无法确认上游模型训练时是否见过这些内容，也无法推断其他口音、日常对话或真实麦克风的识别效果。
