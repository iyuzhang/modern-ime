# Modern IME

**告别灰暗呆板的传统 Linux 输入法——为 Ubuntu 打造的现代 Fcitx5 中文输入法：分层琉璃动效主题、防污染智能个人词库、零截断中英混输、全拼/双拼、一键大词库与离线语音听写，开箱即用。**

在终端输入 `git status`、`llm` 或 `std::vector`，原文直接排首位（代码结构自动直通，纯小写词永不半路截断），标点保持半角；回到文档打 `nihao,shijie.` 或 `3个`、`1.一些说明`，中文整句与全角标点无缝衔接。打快按错立刻退格即自动撤销学习，零污染个人词库；想说话时按住 `F8`，松开即可提交带标点的离线转写文字。

**Ubuntu 24.04 x86_64** · 已在 **KDE Plasma 5.27 / X11** 验证 · **Wayland** 自动适配原生面板

[![CI](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/iyuzhang/modern-ime/actions/workflows/ci.yml) · [**下载 .deb**](https://github.com/iyuzhang/modern-ime/releases/download/v0.3.0/modern-ime_0.3.0_amd64.deb) · [发布说明与校验文件](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0) · [使用手册](docs/usage.md) · [English](README.en.md)

![Modern IME 16 套分层琉璃主题实机展示：赛博霓虹、薄荷猫、晚霞流光、黑金流韵、晴空琉璃与浆果熊](docs/images/themes-showcase.png)

*真实候选窗实机渲染：多层渐变琉璃质感、全彩 Emoji、互动萌宠、离线技术词补全、`v` 模式算式与 `u` 模式拆字注音一览。*

![真实录屏：候选词“蹦出来”弹簧动效、液态滑动高亮胶囊、彩色 Emoji 与互动萌宠动画](docs/images/candidate-motion.gif)

*候选词交错弹簧弹出、液态光轨选词胶囊与打字互动角色动效（支持在设置页一键切换「灵动弹出 / 轻柔渐显 / 关闭」）。*

## 为什么更现代？

| 维度 | 能力 |
| --- | --- |
| **16 套琉璃主题与灵动动效** | 内置 **4 套旗舰流光主题**（赛博霓虹、晚霞流光、黑金流韵、晴空琉璃）、**4 套原创互动萌宠**（薄荷猫、浆果熊、月兔、星辉，随打字轻跳互动）与 **8 套经典明暗主题**；物理弹簧「蹦出来」动效、液态滑动高亮胶囊、彩色 Emoji 字体自适应、滚轮翻页、右键遗忘与 HiDPI 精准缩放。 |
| **防污染个人词库与精准整句** | 彻底告别“误按一次永久霸屏”：上屏后 **1.5 秒延迟学习缓冲**，立刻退格反悔直接零写入撤销；无纠错拼音校验自动拦死错拼与半截韵母（兼容模糊音、双拼与纯声母简拼）；单次选词进第 2 位试用期、确认 2 次晋升首位、多段造词享 72 小时新鲜期、30 天半衰期衰减与竞争降权；真实分词级二元模型学习，长短句纠偏直出首页。 |
| **智能中英混输与离线补全** | 强代码结构（大写/驼峰、数字混合、符号、路径）自动直通，退格删光自动退出直通，数字与中文后的 `/`、`-` 不再误锁英文；纯小写开发词与个人英文排首位且永不截断前缀（`ll`/`llm`、`tr`/`true`、`key`/`keyi` 互不冲突）；内置离线英文技术词补全（自适应大小写）与上下文智能标点。 |
| **全拼、双拼与一键大词库** | 支持全拼及 **7 种内置双拼**（小鹤、自然码、微软、紫光、智能ABC、中文之星、拼音加加）、14 项模糊音与高级拼写纠错；设置页支持**一键安装并校验开源大词库**（中文维基百科 `zhwiki`、网络热词 `web-slang`、萌娘百科 `moegirl`），零重启秒级热重载。 |
| **高效编辑、拆字与快捷输入** | 音节级光标编辑、**`Tab` 单字优先过滤**、以词定字、一键/右键遗忘、简繁切换、可选词后联想；内置 `rq`/`sj`/`xq` 日期时间、全彩拼音 Emoji（单字保留前 3 高频汉字不误触）、`v` 模式金额大写/算式、全拼 `u` 模式拆字注音（`ujinjinjin→鑫`、`ux` Unicode、符号）及 `{date}`/`{time}` 动态短语模板。 |
| **离线语音与现代设置中心** | 本地流式语音识别（按住 `F8` 说话，松开自动恢复标点，音频仅驻留内存，热词仅采纳高置信词条）；全新暗色设置中心内置实时候选动效预览、「自动学习 / 学习中」分级词库管理与结构化诊断。 |

![Modern IME 新版暗色外观设置页，展示实时候选动效预览与 16 套分层琉璃主题](docs/images/appearance.png)

*新版暗色设置中心支持实时候选动效试玩、16 套主题 4×4 预览网格、一键安装大词库与结构化诊断；完整功能见[使用手册](docs/usage.md)。*

## 常用快捷键

| 操作 | 默认按键 |
| --- | --- |
| 单按切换中英文 / 临时中文优先 | 单按 `Shift` / `Ctrl+Alt+Space` |
| 切换中英文标点 / 切换简繁体 | `Ctrl+.` / `Ctrl+Shift+F` |
| 候选翻页 / 以词定字 / 单字优先过滤 | `-` `=`（或滚轮、`PgUp`/`PgDn`） / `[` `]` / `Tab` |
| 预编辑区光标编辑 / 删整音节 | `Ctrl+←/→`、`Home`/`End`、`Delete` / `Ctrl+BackSpace` |
| 遗忘或屏蔽错误候选 | `Ctrl+Delete`、`Ctrl+Shift+1–9` 或右键点击候选 |
| 按住离线说话 / 原样提交 / 取消 | `F8` / `Enter` / `Esc` |

## 安装与试用

其他桌面环境的验证进度见[兼容性记录](docs/status.md)。

1. 从 [Releases](https://github.com/iyuzhang/modern-ime/releases/tag/v0.3.0) 下载 `.deb` 安装包与 `SHA256SUMS`（或按[构建指南](docs/development.md)从 `main` 分支一键打包最新特性）。
2. 在下载目录运行：

   ```bash
   sha256sum --check SHA256SUMS && sudo apt install ./modern-ime_0.3.0_amd64.deb
   ```

3. 从应用菜单打开 **Modern 输入法**，点击 **启用 Modern IME**，在 Fcitx 中选中它即可开始输入。

## 开发与文档

[从源码构建](docs/development.md) · [使用手册](docs/usage.md) · [架构与数据流](docs/architecture.md) · [兼容性记录](docs/status.md) · [贡献指南](CONTRIBUTING.md) · [变更日志](CHANGELOG.md) · [MIT](LICENSE)
