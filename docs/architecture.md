# 架构与关键约束

## 进程与数据流

```mermaid
flowchart LR
    App["应用输入框"] -->|按键| Engine["Fcitx5 插件<br/>libmodernime.so"]
    Engine -->|上屏| App
    Engine <-->|解码与排序| Core["language-core / libime"]
    Core -->|刷新时读取词库| Store[("本地 SQLite")]
    Engine -->|候选快照| UI["候选窗 / Qt Quick"]
    UI -->|鼠标选词与翻页| Engine
    Engine -->|学习与语音会话| Service["Modern IME Service"]
    Service -->|更新通知与语音结果| Engine
    Settings["设置 / Qt Quick"] <-->|配置、词库与设备| Service
    Service -->|写入词库与偏好| Store
    Service <-->|语音控制与转写| Worker["语音 Worker / sherpa-onnx"]
    Mic["麦克风"] -->|PipeWire 音频| Worker
```

引擎、候选窗、设置、Service 和语音 Worker 之间的跨进程消息通过会话 D-Bus 传递。

| 组件 | 职责 |
| --- | --- |
| `libmodernime.so` | Fcitx5 输入法引擎（拆分主编排 `engine.cpp`、组合/编辑/标点 `engine_composition.cpp`、X11/Wayland 候选窗桥接 `engine_ui.cpp` 与语音控制 `engine_voice.cpp`）。 |
| `language-core` | 编排层 `LanguageCore` 协调 `PinyinEngine`（libime 全拼/7 种双拼、模糊音与 `CommonTypo`/`AdvancedTypo` 纠错、多词库热重载、`UserDict` + `HistoryBigram` 持久学习、`PinyinPrediction` 联想）、`InputClassifier`（中英智能判定）、`EnglishCompleter`（离线英文与技术词前缀补全）、`PunctuationEngine`（智能标点与成对引号）、`SpecialInputResolver`（`v` 模式/日期时间/Emoji/动态短语模板）、`UModeResolver`（全拼拆字/Unicode/符号）与 `OpenCCConverter`（动态加载 `libopencc` 简繁转换）。 |
| `modern-ime-candidate-ui` | 通过 `org.modernime.UI1` 接收完整快照并渲染无焦点候选窗，支持分词预编辑、光标编辑指示、鼠标滚轮翻页、右键遗忘词条与胶囊标签；Wayland 前端自动回退到 Fcitx5 原生面板定位。 |
| `modern-ime-service` | 直接持有轻量 `LexiconStore`（不常驻 libime 语料模型），保存配置与合并提交事务、发现并热重载/删除扩展词库、管理 voice worker、修复 Fcitx profile。 |
| `modern-ime-voice-worker` | 常驻但暂停指定 PipeWire source，按会话采集音频并执行 VAD、流式 ASR 和标点恢复。 |
| `modern-ime-settings` | 通过 Service D-Bus 管理输入策略、全拼/双拼、模糊音与纠错、英文补全、标点、词库搜索/备份/一键安装扩展词库、外观、快捷键与语音设备。 |

键盘链路：`KeyEvent → engine → language-core → Fcitx InputPanel/UI1 → commitString`。

语音链路：`F8 → engine → Service → worker → PipeWire/ASR → Service/UI1 → engine commitString`。

## 持久化与接口

- Service 接口定义：`data/dbus/org.modernime.Service1.xml`。
- 配置：`$XDG_CONFIG_HOME/modern-ime/config.json`。
- 个人词库与中英文选择偏好：`$XDG_DATA_HOME/modern-ime/user.db`。
- libime 动态用户词典与二元语言模型历史：`$XDG_DATA_HOME/modern-ime/libime/user.dict`、`user.history`。
- 扩展词库目录：`$XDG_DATA_HOME/modern-ime/dicts/`（自动加载 `.dict`/`.txt`，同时自动加载 `/usr/share/libime/extb.dict` 并兼容 `/usr/share/fcitx5/pinyin/dictionaries/`）。
- 模型和运行时：`$XDG_DATA_HOME/modern-ime/models/`、`runtime/`。
- 日志：`$XDG_STATE_HOME/modern-ime/modern-ime.jsonl`。
- 音频使用内存环形缓冲，不写入音频文件。

## 不应破坏的实现约束

1. `CandidateSnapshot` 使用每次引擎启动唯一的 `producer_id`，同一 producer 内才比较全局递增 `sequence`。否则 Fcitx 重启后，新快照会被候选 UI 当作旧数据丢弃。
2. Qt/X11 的 Fcitx 光标矩形是物理像素，独立 Qt 候选窗使用逻辑坐标。`CandidateController` 必须按目标屏幕 DPR 逆变换，避免 150% 缩放被应用两次。
3. X11 候选窗必须不接受焦点，并使用 `X11BypassWindowManagerHint`；每次可见快照后重新 `raise()`，避免被 Plasma popup 遮挡。
4. 候选窗不参与桌面会话恢复，避免与 systemd/引擎按需拉起的实例争抢 `org.modernime.UI1`。systemd 单元只能挂到 `graphical-session.target`，安装时需导入当前图形会话环境。
5. X11 长按 F8 会产生自动重复的 release/press 对。引擎需忽略明确的 repeat，并保留短 release debounce，不能在每个合成 release 上结束录音。
6. 引擎异步发起语音启动和结束请求，通过 Service 的 `VoiceUpdated` 接收结果。最终提交在 Fcitx 延迟事件中完成，并校验 session、当前焦点和 focus generation。
7. `RepairFcitx` 只能向当前输入法组补回 `modernime`，不得调用会重置整个列表的 `ResetIMList`。
8. `.monitor` source 是输出监听设备，不能作为麦克风保存。敏感输入上下文不得启动语音。
9. 所选麦克风在线时，worker 必须先建立暂停的 PipeWire 流并后台预热模型；设备离线时不得无意义常驻大模型。冷启动会话需先激活采集再等待模型，保证首句音频进入环形缓冲。暂停状态不得接收或保存采样。
10. ASR 模型通过受限的 `model.json` manifest 解析。只有 transducer + `modified_beam_search` 可启用热词；`cjkchar+bpe` 模型必须同时提供 `bpe_vocab`。
11. 个人词条的选择计数必须和词条 upsert 在同一 SQLite 事务中分别执行；`sqlite3_prepare_v2` 不会自动执行同一字符串中的后续 SQL。分段组句结束时必须额外记录完整读音和完整输出。Service 成功修改词库后发出 `LexiconChanged`；引擎通过挂接到 Fcitx 事件循环的原生 D-Bus 监听刷新不可变词库快照，不能依赖未运行的 Qt 事件循环，也不能在按键热路径查询 SQLite。
12. 语音热词最多 256 条，必须去重并按词条类型/晋升状态筛选（仅人工词条、固定词或达到晋升门槛且未衰减的自动学习多字词进入热词）；`cjkchar` 模型还要逐字符校验 `tokens.txt`，不能把 OOV 字符交给解码器。
13. 中英文偏好使用独立的 `input_preference` 表，按全局和应用作用域同时计数，最近一次选择用于平局裁决。原文选择不得写成拼音词条或进入语音热词。引擎只读取 `LexiconChanged` 后刷新的不可变偏好快照，不得在按键热路径查询 SQLite，也不得持久化光标周边文本。
14. 用户级桌面启动器不能依赖交互式 shell 的 `PATH`。安装脚本必须把 `modern-ime-settings.desktop` 的 `Exec` 改写为当前用户前缀下的绝对路径，并刷新桌面应用数据库。
15. 流式 ASR 的中间假设不得送入离线标点模型；只在会话最终化时对完整文本恢复标点。标点推理异常必须降级为原始识别文本，不能越过动态加载的 C API 导致 worker 退出。
16. 带降噪门限的设备在开口前可能只传入全零采样。保持听写时，连续 2.5 秒全零才重建一次 PipeWire 流。重连后仍持续 2.5 秒全零则返回 `AudioStreamSilent`。未重连且短按不足 500 毫秒时，无人声按 `EmptySpeech` 处理。
17. 候选窗把鼠标动作定向发回快照的 D-Bus 发送方。引擎校验候选 UI 的当前总线所有者、producer、候选页版本、焦点和当前 Fcitx 候选列表，再复用正常的选择或翻页流程。候选列表、页码或输入上下文切换会使旧版本失效，光标位置刷新仍可使用同一版本。
18. 引擎在中文上屏后使用 1.5s 延迟学习缓冲（`pending_commit`）：紧跟退格反悔直接零写入丢弃，对已晋升词条退格删光或改选竞争词则记负反馈降权（不破坏性清空全局 `HistoryBigram`）；仅非默认选词、多段组句或续命已有词条且通过无纠错拼音校验的多字纯汉字才写入 `user.db`，单次选词进试用期第 2 位，确认 2 次或 72 小时内新造词才晋升首位，按 30 天半衰期自然衰减；通过 `RecordCommitV2`/`PenalizeLexeme` 落盘，清空学习通过 `LearnedCleared` 显式清空 `libime` 用户模型；`user.dict` / `user.history` 采用延迟防抖原子落盘，按键热路径零磁盘 I/O。
19. Wayland 前端在默认 `candidate_ui_mode=auto` 下不接管 `customInputPanelCallback`，把渲染与光标跟随交还 Fcitx5 原生 `InputPanel`，避免客户端窗口无法定位；X11 前端保持使用自绘 Qt Quick 候选窗。
20. `OpenCCConverter` 通过 `dlopen` 按需动态加载系统 `libopencc`，在无 OpenCC 环境下优雅降级为原文，不引入硬性构建依赖。
21. 扩展词库热重载只卸载 `extra_dict_start_index_` 之后的外部词库槽位（不动 `SystemDict`、`UserDict` 与 `extb.dict`），通过 `DictionariesChanged` 信号通知引擎立即刷新；`DeleteDictionary` 仅允许删除 `$XDG_DATA_HOME/modern-ime/dicts/` 目录下的单级 `.dict`/`.txt` 文件。
22. `u` 模式（拆字/Unicode/符号）仅在全拼下启用，避免劫持双拼中的 `u`（`sh` 声母），且不覆盖已识别的开发词或英文词；英文前缀补全选中时将偏好记录到补全后的完整英文词而非残缺前缀。

## 当前候选和提交规则

自动模式把输入视为一个尚未决定语言的词元。大写/驼峰、数字混合、`._-/@:+#>` 等代码结构、内置开发词和低歧义 Shell 命令（包括 `ls`、`ll`、`llm`、`cd`、`pwd`、`rg`、`git` 等）、URL/邮箱能力标记、路径/参数前缀和光标前代码分隔符会提高原文优先级；应用名只作为个人偏好的作用域，不会把整个 IDE 粗暴切成英文。为了彻底杜绝纯小写前缀在键入途中截断更长英文词或中文词（如 `ll` 截断 `llm`/`llama`、`tr` 截断 `true`、`int` 截断 `interface`、`stat` 截断 `status`、`key` 截断 `keyi`），只有强结构化代码信号（大写字母、数字、代码符号、URL/邮箱/路径前缀上下文）才会触发即刻自动提交并在当前词元内直通（空格、回车或普通分隔符结束直通）；所有纯小写词元（包括开发词与个人英文偏好）均保留可编辑预编辑，首位展示原文并附带英文补全，通过边界键确认（`Space` 提交词元加空格、`Enter` 提交原文、标点键按智能标点提交）。若没有强信号，则沿用中文候选顺序：未禁用用户词条 → 高分整句 → 少量单字/短词前缀 → 其余整句/前缀 → 原文回退。中文优先模式始终使用后一顺序，英文直输模式不建立组合。

智能模式下，`Ctrl+Alt+Space` 默认切换当前输入上下文的“智能混合 / 临时中文”，快捷键可配置。临时中文使用与固定中文优先相同的候选和提交规则，禁止开发词自动直输；已有预编辑会立即按中文模式重新生成候选。其它 Ctrl 组合键交给应用，不触发模式切换；输入上下文失焦或重置后恢复智能模式。该行为由 `control_mode_toggle` 开关及 `mode_toggle_hotkey` 快捷键控制，旧版 `shift_mode_toggle` 仍可读取为开关；固定中文优先和英文直输模式不受此快捷键影响。

用户选择原文或中文候选后，Service 在一个事务中更新全局与当前应用两条偏好记录，再通过 `LexiconChanged` 热更新引擎。应用内记录权重高于全局记录；计数相同时以最近一次选择为准。普通小写拼音的一次原文选择只视为弱信号，至少重复选择两次才提升为英文，避免一次误按让 `nihao` 永久排在首位；已知开发词仍可在一次明确选择后学习。强结构代码词元已经自动直通，因此后续 `Space` 和 `Enter` 是应用收到的正常边界键。预编辑期间，默认由输入法消费 `Enter` 并提交原文；原文排在首位时，`Space` 同时提交词元和空格，标点键在提交词元后通过同一顺序通道提交对应中英文标点。候选窗以“代码”“开发词”“个人英文”“英文”等注释说明原文与补全来源。

libime 候选同时保存其格路径的输入终点；选择前缀候选时，引擎把已选汉字保留在预编辑区，只对剩余拼音重新生成候选，最后一段选完后才一次性提交整句，并学习完整“原始拼音 → 组句结果”映射。启用 `insert_spacing` 时，提交链路根据临时的光标前一个字符为中英文边界补空格，但不会保存周边文本。

`normalizeForCommit` 合并连续空白并去掉尾部空白。语音 worker 的流式预览只做轻量文本清理；松开 F8 后使用本地 CT-Transformer 对完整结果恢复一次标点，清理标点前空格并保证句末标点。模型漏判、临时不可用或 ONNX Runtime 推理异常时，提交链路为中文/英文分别补 `。`/`.`，但不终止识别进程。Service 将固定/手动词条和达到门槛的已学习词条写入 `voice-hotwords.txt`，模型重载后用于 ASR 上下文偏置。单字学习词不进入热词，两字学习词至少被选择两次，三字及以上学习词可以保留；热词文件经过字符安全校验和模型词表过滤。数字、日期和单位尚未做完整逆规范化。
