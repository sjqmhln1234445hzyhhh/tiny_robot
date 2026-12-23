# 小眠 · 纸壳小机器人

一个巴掌大的桌面小机器人：ESP32-S3 + 0.96 寸黑白 OLED + 单个触摸模块。插电即用、没有开关机；手机连上机器人热点打开网页，可以在「聊天」「学习」「设置」三个模块之间切换。AI 聊天调用 DeepSeek，回复文字显示在小屏幕上；学习模式内置 1500 个考研核心高频词，可以离线背单词。

> 只用 USB 供电，不需要电池、不需要焊接、不接 5Vin。

---

## 当前功能

- **插电常开**：开机直接进入 AI 待机，不再有开关机、黑屏或深度睡眠。
- **模式切换**：长按触摸约 1.2 秒，在「AI 待机」和「背单词模式」之间切换。进入背单词模式时屏幕显示「开始背单词啦~」，再次长按退出后回到 AI 待机。
- **背单词触摸**：在手机上点词表开始后，小眠屏幕持续显示当前单词和英式音标；**短按一次**显示中文释义（释义超过 4 行会自动向上滚动并保持）；**双击**进入下一个单词。1500 词背完后显示「这一轮背完啦~」，可在手机词表再点一次重新开始。
- **手机学习页**：和聊天、设置并列的「学习」模块，提供词表「考研核心高频词（1500词）」。需要先在机器人上长按进入背单词模式，再点词表开始；手机页不显示单词和释义，只显示进度、操作按钮和例句。短按小眠显示释义后，手机才显示英文例句和中文翻译。提供「发音」（调用手机浏览器 `speechSynthesis`，不支持时自动隐藏）和「下一个」（与双击小眠等效）。
- **AI 模式显示**：待机和 AI 思考等待时，屏幕居中显示两行「我是小眠，很高兴为你服务~」；收到回复后显示 AI 回复文字并自动滚动，回复结束后回到待机文字。
- **手机网页**：机器人开热点，网页有「聊天」「学习」「设置」三个模块。聊天页只显示你发的消息和输入框，不显示机器人回复，不保存聊天记录；背单词期间聊天输入会被禁用，服务端也会拒绝聊天请求。设置页可填 Wi-Fi、选择模型、填 API Key 并保存。
- **AI 对话**：接入 DeepSeek API，默认 `deepseek-flash`，可切换 `deepseek-v4-pro`；最近 3 轮短期记忆只存在内存里，重启清空。
- **联网搜索**：`deepseek-flash` 支持 DeepSeek 内置的联网搜索和网页读取工具（模型自行决定是否使用）；`deepseek-v4-pro` 当前不支持这些工具，只做普通聊天。
- **离线词库**：1500 个考研核心高频词存放在 16MB Flash 的 LittleFS 数据分区，学习模式不需要外网；包含单词、音标、中文释义、例句和例句翻译。
- **NTP**：联网后自动对时，时区 `CST-8`；NTP 代码保留，但当前没有依赖时间的显示内容。
- **人设**：小眠，用户是「渚叙」，人设写在 `src/main.cpp` 的 `SYSTEM_PROMPT` 里。

### 已删除的旧功能

- 长按开关机、深度睡眠、NVS 电源状态与触摸唤醒
- 短按随机显示 wink / 微笑 / 「主人我在~」/「我来了~」
- 早上/深夜短按随机问候
- 双击随机励志短句/诗词
- 三击随机显示今日运势/随机夸夸/当前时间日期
- 回复显示时短按暂停/继续、三击收起并显示彩蛋
- 待机 sleep 脸、思考微笑脸、wink 脸以及眨眼/眼皮轻动/Z z 漂动动画
- 心情、亲密度、互动统计等本地记录
- 旧版表情参考图、音频、舵机、音乐等素材（未参与当前固件）

---

## 硬件

| 硬件 | 说明 |
|---|---|
| ESP32-S3-DevKitC-1 N16R8 44 脚 | 主控，16MB Flash + 8MB PSRAM |
| 0.96 寸 SSD1306 OLED I2C 4 针 | 显示待机文字、AI 回复、单词/音标、中文释义 |
| TTP223 电容触摸模块 | 长按切换学习模式；学习时短按显示释义、双击下一个词 |
| 杜邦线 | 母对母即可 |
| USB-C 数据/充电线 | 烧录和供电 |
| 5V USB 充电宝（可选） | 外出供电 |

所有模块共用 3.3V 和 GND，**不要给 OLED 或 TTP223 接 5V**。

### 接线

OLED：

| OLED 丝印 | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | IO8（丝印 8） |
| SCL | IO9（丝印 9） |

TTP223：

| TTP223 丝印 | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| OUT / I/O / SIG | IO4（丝印 4） |

补充：

- OLED 地址通常是 `0x3C`，少数是 `0x3D`，代码会自动尝试。
- TTP223 使用 3.3V 供电，OUT 默认摸高松低；代码里 `TOUCH_ACTIVE_HIGH = true`。
- 如果模块丝印顺序不同，以模块丝印为准。
- 如果 OLED 上下颠倒，把 `U8G2_R0` 改成 `U8G2_R2` 后重新烧录。

---

## 编译和烧录

使用 PlatformIO。当前固件同时需要烧录**程序**和 **LittleFS 词库数据**两部分。

```powershell
# 编译程序
D:\python_download\Scripts\pio.exe run

# 烧录程序，端口按实际改
D:\python_download\Scripts\pio.exe run -t upload --upload-port COM5

# 烧录 LittleFS 词库（首次安装或更新 data/vocab 后必须执行）
D:\python_download\Scripts\pio.exe run -t uploadfs --upload-port COM5

# 只看不烧：构建词库镜像
D:\python_download\Scripts\pio.exe run -t buildfs

# 串口日志，默认 115200
D:\python_download\Scripts\pio.exe device monitor --port COM5 --baud 115200
```

`platformio.ini` 已配置：

- `platform = espressif32@6.11.0`
- `board = esp32-s3-devkitc-1`
- 16MB Flash；自定义分区表 `partitions_16mb.csv`
- `board_build.filesystem = littlefs`
- `core_dir = C:\pio`，避免 Windows 中文用户名导致编译器问题
- 固件日志通过 UART0（`Serial0`）输出；开发板 USB 转串口（COM5）可直接看到启动和配网日志

### 分区和升级

`partitions_16mb.csv` 的布局：

| 分区 | 偏移 | 大小 | 说明 |
|---|---|---|---|
| `nvs` | `0x9000` | 20 KB | Wi-Fi、API Key、模型设置，位置和大小与旧版一致 |
| `otadata` | `0xE000` | 8 KB | OTA 状态 |
| `app0` | `0x10000` | 4 MB | 固件（OTA 槽 0） |
| `app1` | `0x410000` | 4 MB | 预留固件槽（OTA 槽 1） |
| `spiffs`（LittleFS） | `0x810000` | `0x7F0000`（约 7.94 MB） | 离线词库 |

- 升级程序不会擦除 NVS，所以 Wi-Fi、API Key 和模型选择会保留。
- 升级程序也不会擦除 `0x810000` 开始的 LittleFS 数据；只有执行 `uploadfs` 才会重写词库分区。
- 烧录 `upload` 和 `uploadfs` 分开执行即可，顺序不限；新板或换词库后请确认已经 `uploadfs`。
- 启动时串口会打印 `LittleFS total=... used=...` 和 `Vocab ready: ... 1500 words`，可作为词库是否上传成功的检查。

---

## 开机、模式与触摸

### 常开和 AI 待机

- 插上 USB 后直接启动，进入 AI 待机，屏幕显示「我是小眠，很高兴为你服务~」。
- 没有开关机、屏幕熄灭或深度睡眠；短按、双击只在背单词模式下有意义。
- 旧版 NVS 里的 `power` 键不再读取或写入，也不会影响启动。

### 模式切换

- **AI 待机 → 背单词模式**：长按触摸约 1.2 秒。进入后屏幕显示「开始背单词啦~」，等待手机点词表开始。
- **背单词模式 → AI 待机**：再次长按约 1.2 秒。会清空当前单词/释义/例句状态，屏幕回到 AI 待机。
- 进入背单词模式时，如果屏幕正在滚动 AI 回复，会先收起回复；背单词期间 `/api/chat` 返回 409「正在背单词，先长按小眠退出」。

### 背单词流程

1. 在机器人上长按约 1.2 秒，屏幕出现「开始背单词啦~」。
2. 手机打开网页「学习」页，点击词表「考研核心高频词（1500词）」。未进入背单词模式时词表是锁定状态，点击会提示先长按小眠。
3. 开始后，小眠屏幕持续显示**单词 + 英式音标**；手机显示「第 N / 1500 个」，不显示单词和释义。
4. **短按一次**小眠：屏幕切换为中文释义；如果释义超过 4 行，初始停留 1.8 秒后每 1.3 秒向上滚一行，滚到底后保持。此时手机才显示英文例句和中文翻译。
5. **双击**小眠或点手机「下一个」：进入下一个单词，释义和例句重新隐藏。
6. 最后一个词再点「下一个」：屏幕显示「这一轮背完啦~」，手机词表变为「再背一轮」；再点词表可以从第 1 个词开始新的一轮。
7. 长按约 1.2 秒退出学习模式，回到 AI 待机。

触摸识别说明：

- 长按阈值约 1200ms；长按触发后松手不会再被当作单击或双击。
- 第一次松手后等待约 340ms 判断是否还有第二下：没有第二下才执行「短按显示释义」；第二下松手立即执行「下一个」。
- 学习进度只存在运行内存里，退出学习模式或重启后不会保存。

---

## 显示

- OLED 尺寸 0.96 寸，分辨率 128×64，单色黑白。
- 当前不再绘制任何表情。
- **AI 模式**：
  - 待机以及 AI 思考等待时，屏幕居中显示两行待机文字，合起来是「我是小眠，很高兴为你服务~」。
  - 收到 AI 回复或错误提示时改为显示回复文字；回复结束后回到待机文字。
  - 回复文字排版：4 行以内居中显示；超过 4 行时初始等待 2 秒，之后每 1.5 秒向上滚一行，直到完整内容都出现过；滚到底后停留约 4.5 秒；短回复至少显示 15 秒，然后回到待机文字。
- **背单词模式**：
  - 等待开始：居中显示「开始背单词啦~」。
  - 单词页：居中显示单词（DejaVuSans-Bold 14px 子集）和下方英式音标（DejaVuSans 11px 子集，包含数据集所需的 IPA 字符）；屏幕持续保持，不自动切换。
  - 释义页：中文使用 U8g2 内置 `wqy12` 字体，最多显示 4 行；4 行以内垂直居中，超过 4 行自动滚动并停在最后。
  - 一轮背完：居中显示「这一轮背完啦~」。

---

## 手机网页

机器人会开热点：

- 热点：`XiaoMian-B0B4`（不同板子会按 MAC 生成 `XiaoMian-XXXX`）
- 密码：`12345678`
- 管理页：`http://192.168.4.1`
- mDNS：`xiaomian.local`

机器人同时作为 STA 连接配置的 2.4G Wi-Fi（例如手机热点）来访问外网。

### 聊天页

- 只显示你发的消息和输入框
- 不显示机器人回复
- 不保存聊天记录，刷新/重开页面清空
- 背单词期间输入框和发送按钮会被禁用，顶部显示「正在背单词，暂不能聊天」提示

### 学习页

- 词表：**考研核心高频词（1500词）**
- 点击词表开始（**必须先长按小眠进入背单词模式**；未进入时点击会提示并保持锁定）
- 进行中显示当前进度、引导文字和两个按钮：
  - **发音**：使用手机浏览器 `speechSynthesis` 朗读当前单词；浏览器不支持语音合成时按钮自动隐藏
  - **下一个**：与双击小眠等效，进入下一个单词
- 手机页面**不显示单词和中文释义**；短按小眠显示释义后，才显示英文例句和中文翻译
- 页面每约 0.8 秒同步一次机器人状态，所以在小眠上短按/双击后手机界面会自动跟上
- 长按小眠退出后，学习页回到词表提示状态，聊天页恢复可输入

### 设置页

- Wi-Fi 名称
- Wi-Fi 密码
- DeepSeek 模型
- API Key
- 保存按钮

保存后机器人会重新连接 Wi-Fi；页面可能需要刷新。设置保存在 NVS，不会被程序升级或词库升级清除。

### 学习 API

| 方法 | 路径 | 说明 |
|---|---|---|
| `GET` | `/api/study/state` | 返回当前模式、进度、是否已显示释义，以及手机读音所需的隐藏 word 字段；例句只在已显示释义后返回 |
| `POST` | `/api/study/start` | 仅在机器人已进入学习模式且词库就绪时开始新一轮 |
| `POST` | `/api/study/next` | 下一个单词；最后一个词后进入完成状态 |
| `POST` | `/api/chat` | 学习模式下返回 HTTP 409，不调用 DeepSeek |

---

## 词库与数据

### 数据来源和许可

- 词表来自开源项目 **exam-data/NETEMVocabulary**：
  - 仓库：<https://github.com/exam-data/NETEMVocabulary>
  - 使用文件：`netem_beyond_ks3000.json`（2025 考研英语大纲中高中课标以外的 2699 词，按真题词频顺序排列）
  - 按词频顺序选取前 **1500** 个单词，首词 `accord`，末词 `invasion`
- 每个词条保留字段：单词 `word`、英式音标（多个读音只取第一个）、中文释义 `meaning`、例句 `example`、例句翻译 `example_zh`
- 词表数据采用 **CC BY-NC-SA 4.0** 许可，仅用于非商业学习用途；许可原文见 <https://github.com/exam-data/NETEMVocabulary/blob/master/LICENSE>；例句原文另遵循各自来源许可（详见上游仓库 `docs/sources.md`）
- 单词和音标屏幕字体来自 **DejaVu Sans** 子集（Bitstream Vera / DejaVu 许可）；HTML 介绍页内嵌字体来自 **Noto Serif SC** 子集

### 文件结构

`data/` 目录会被 PlatformIO 打包成 LittleFS 镜像上传到设备：

| 文件 | 大小 | 说明 |
|---|---:|---|
| `data/vocab/meta.json` | 148 B | 词表名称、词数、数据/索引文件名 |
| `data/vocab/core.tsv` | 391,138 B | 1500 行，每行 `单词\t音标\t释义\t例句\t翻译`，UTF-8 |
| `data/vocab/core.idx` | 6,004 B | 1501 个 little-endian uint32 字节偏移（1500 行起点 + 文件末尾） |
| 合计 | 397,290 B | 写入 LittleFS 后实际占用约 422 KB（含文件系统开销） |

固件运行时每次只按索引读取一行，不会把整本词库加载到内存。

### 重新生成词库和字体

```powershell
# 从上游 JSON 重新生成 data/vocab/*（需要网络或加 --source 指定本地 JSON）
python tools\build_vocab.py

# 重新生成自定义屏幕字体（需要 U8g2 的 bdfconv 工具，以及 Pillow）
python tools\build_vocab_fonts.py --bdfconv path\to\bdfconv.exe `
  --word-ttf path\to\DejaVuSans-Bold.ttf --ipa-ttf path\to\DejaVuSans.ttf

# 修改 docs/current-features.html 文案后，重新裁剪并嵌入 Noto Serif SC WOFF
python tools\build_docs_font.py
```

`docs/current-features.html` 是可离线打开的功能介绍页（纯白背景、中间一条细黑竖线，内嵌 Noto Serif SC 可变字体子集），修改文案后请重新运行 `tools/build_docs_font.py`，否则新汉字可能缺字。

---

## 时间与本地记录

- 连上 Wi-Fi 后自动用 NTP 对时，时区为 `CST-8`（中国标准时间）。
- NTP 服务器：`ntp.aliyun.com`、`pool.ntp.org`、`time.google.com`。
- NTP 功能保留，但当前没有显示时间、日期或问候的界面。
- 没有 RTC，断电后要等 Wi-Fi 连上并重新对时。
- NVS 命名空间 `paperbot` 只保存 Wi-Fi、API Key 和模型；不保存聊天记录、学习进度、统计或互动状态。

---

## DeepSeek

```text
POST https://api.deepseek.com/chat/completions
```

模型：

| 页面选项 | API model | 说明 |
|---|---|---|
| DeepSeek V4.1 Flash（快） | `deepseek-flash` | 默认，日常聊天快 |
| DeepSeek V4 Pro（更强） | `deepseek-v4-pro` | 更强，但更慢、更贵 |

联网搜索：

- `deepseek-flash` 支持 DeepSeek 内置的 `deepseek_web_search` 和 `deepseek_read_url` 工具
- `deepseek-v4-pro` 目前不支持这两个联网工具；选 Pro 时只做普通聊天，不会搜索
- 模型自己决定是否需要搜索或读链接
- 搜索可能需要更久；要联网搜索请先用 Flash

人设和记忆：

- 人设写在 `src/main.cpp` 的 `SYSTEM_PROMPT`
- 姓名：小眠
- 用户：渚叙
- 没有性别的小机器人 / 小桌宠
- 最近 3 轮对话保存在内存里，重启清空；网页不显示也不保存
- 等待回复期间屏幕保持待机文字；请求进行中再发消息会返回「小眠还在想上一个问题」
- 背单词模式下不会调用 DeepSeek；聊天接口直接返回「正在背单词，先长按小眠退出」

API Key 只保存在机器人 NVS（命名空间 `paperbot`）里，不会写进仓库。

---

## 常见问题

### 屏幕黑、热点搜不到

- 当前版本没有开关机或深度睡眠，插上 USB 应该直接进入 AI 待机。
- 检查 USB 供电、OLED 接线（VCC 3V3、GND、SDA IO8、SCL IO9）。
- 串口（COM5，115200）应能看到 `XiaoMian booting...`、`OLED addr=... begin=ok` 和 `AP: XiaoMian-XXXX`。

### 短按或双击没反应

- 只有进入背单词模式并且已经在手机点词表开始后，短按/双击才有效。
- 先长按约 1.2 秒进入学习模式，屏幕应显示「开始背单词啦~」。
- 短按有约 340ms 的双击判定等待，稍等一下才会显示释义；双击请在两下之间快速完成。
- AI 待机模式下短按、双击按设计无动作，只响应长按切换学习模式。

### 学习页词表点不动 / 提示先长按小眠

- 这是设计行为：必须先在机器人上长按进入背单词模式，词表才会解锁。
- 如果长按后手机仍显示未进入，刷新页面或确认热点连接正常。

### 学习页提示词库未上传

- 需要执行 `pio run -t uploadfs --upload-port COM5` 烧录 `data/vocab`。
- 启动串口日志应包含 `LittleFS total=8323072 used=...` 和 `Vocab ready: 考研核心高频词, 1500 words`。
- 确认 `partitions_16mb.csv` 和 `platformio.ini` 的 `board_build.filesystem = littlefs` 没有被改掉。

### 发音按钮不见了

- 手机浏览器不支持 `speechSynthesis` 时，「发音」按钮会自动隐藏，只剩「下一个」。
- 部分浏览器需要系统安装英文语音包；没有网络时语音仍由手机本地合成（取决于系统）。

### Wi-Fi 连不上

- ESP32 只支持 2.4G Wi-Fi；5G 频段连不上。
- 手机热点用 2.4G/兼容模式。
- 校园网需要网页登录的，机器人连不上。

### 页面是旧的

- 手机浏览器刷新，或者关掉页面重新打开 `http://192.168.4.1`。
- 首页响应已带 `Cache-Control: no-store`，正常刷新即可拿到新页面。

### API 报错

- `401`：API Key 无效
- `402`：DeepSeek 余额不足
- `429`：请求太快
- `409`：正在背单词，先长按小眠退出再聊天
- 模型报错或超时：先在设置里切回 `deepseek-flash`
- 检查机器人是否已经连上 Wi-Fi

### 屏幕花屏/不亮

- 确认 OLED VCC 接 3V3，不是 5V
- 确认 SDA 接 IO8、SCL 接 IO9
- 确认 GND 共地
- 如果上下颠倒，改 `U8G2_R0` → `U8G2_R2`

### 上传失败

- 确认端口号，例如 `COM5`
- 换电脑后置 USB 口
- 如果板子有 BOOT 键，按住 BOOT 再点 RST 进入下载模式
- 确认 `platformio.ini` 里的 `core_dir = C:\pio` 路径存在
- 首次使用自定义分区表时，先执行 `upload` 再执行 `uploadfs`

---

## 项目文件

| 文件 | 作用 |
|---|---|
| `src/main.cpp` | 引脚、常开启动、模式切换、触摸识别、词库读取、屏幕显示、Wi-Fi、DeepSeek、NTP、学习 API |
| `src/web_page.h` | 手机网页 HTML/CSS/JS（聊天 / 学习 / 设置） |
| `src/vocab_fonts.h` | 单词和音标用自定义 U8g2 子集字体 |
| `data/vocab/meta.json` | 词表元信息 |
| `data/vocab/core.tsv` | 1500 条离线词库正文 |
| `data/vocab/core.idx` | 词库行偏移索引 |
| `partitions_16mb.csv` | 16MB Flash 分区表（保留 NVS 与 OTA 槽，LittleFS 约 8MB） |
| `platformio.ini` | PlatformIO 编译配置 |
| `tools/build_vocab.py` | 从上游词表生成 `data/vocab/*` |
| `tools/build_vocab_fonts.py` | 生成 `src/vocab_fonts.h` |
| `tools/build_docs_font.py` | 重新裁剪 HTML 介绍页内嵌字体 |
| `docs/current-features.html` | 离线功能梳理页（纯白、单竖线、内嵌 Noto Serif SC） |
| `README.md` | 本文件 |

---

## 当前限制

- 只支持 USB 供电，没有电池、麦克风、喇叭、摄像头、舵机。
- 机器人回复只在 OLED 上显示，网页聊天页不显示回复。
- 网页聊天记录不保存；AI 仅有最近 3 轮内存记忆。
- 联网搜索和 DeepSeek 调用需要外网和有效 API Key；只有 Flash 支持内置联网工具。
- 学习模式与 AI 聊天互斥；必须长按小眠退出学习模式后才能继续聊天。
- 手机学习页不显示单词和中文释义；例句/翻译只在短按小眠显示释义后出现。
- 学习进度不保存，退出学习模式或重启后重新从词表开始。
- 当前只有一份固定词表「考研核心高频词（1500词）」；更换词库需要重新生成数据并同时重新生成屏幕字体子集。
- 当前没有表情、AI 模式下短按/双击本地互动。
- 时间同步依赖 NTP；没有 RTC，断电后要等 Wi-Fi 连上并重新对时；当前不使用时间显示。
