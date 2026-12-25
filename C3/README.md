# LtVoxMini / ESP32-C3

24 kHz 三声线离线语音合成。单核 RV32IMC 定点推理，支持中英混读、句内切换声线、0.5 到 2 倍语速和流式 PCM。示例从 GPIO10 输出 PDM，无需 PSRAM。

从项目的 **Releases** 下载 C3 工程 `LtVoxMini-C3.zip`、独立组件 `ltvox-mini-esp32c3-component.zip` 或预编译固件 `LtVoxMini-C3-PDM.zip`。固件的分区地址和串口命令见[烧录说明](tools/FIRMWARE.md)。

双平台源码包 `LtVoxMini.zip` 自带 S3 离线试听页。在源码根目录用浏览器直接打开 `S3/dist/LtVoxMini-S3.html` 即可试听。网页使用 S3 合成引擎。

## 编译

在 ESP-IDF 6.1 终端进入双平台源码的 `C3/` 或单平台源码包的 `LtVoxMini-C3/`，运行 `idf.py build`。也可以在双平台源码根目录运行 `idf.py -C C3 build`。默认应用镜像为 C3 工程下的 `build/LtVoxMini.bin`。工程目标为 ESP32-C3，构建时直接使用随包的模型和词表。

默认配置为 160 MHz、4 MiB Flash、QIO 80 MHz、12 KiB 主任务栈。分区见 [partitions.csv](partitions.csv)。示例的 factory 应用位于 `0x10000`。已有设备须核对实际分区表和启动分区。完整构建的烧录参数以 `build/flash_args` 为准。

| 选择 | 在本目录运行 |
|---|---|
| 默认配置 | `idf.py build` |
| 省 SRAM | `idf.py -B build_lite -DLT_MINI_HOT=OFF -DLT_MINI_DIRECT_PHASE=ON build` |
| 关闭 03 声线的韵律修正 | `idf.py -B build_no_residual03 -DLTVOX_MINI_RESIDUAL03=OFF build` |

各构建目录独立保存 CMake 选项。组件采用三点时序卷积与连续相位合成，三条声线共用文本前端和声学主干。构建时从 `components/ltvox_mini/models/fast/` 链接 01、02、03 的 Q12 声线参数。

共享声学主干 69,200 B，加上三份各 12,080 B 的声线参数，共 **105,440 B（约 103 KiB）**，不含词典和另行编译的参数。`voice.s64` 内含主干、中文词典和音素映射等数据，共 114,100 B，与三份 `.lva` 文件合计 **150,340 B**。

省 SRAM 配置直接从 Flash 读取权重和相位表，适合需要为播放缓冲或其他任务预留更多片内内存的应用。

## 03 声线的韵律修正

03 声线默认针对“左右”一类连读调整音高和频谱。可发送 `[03]左右。` 试听。模型根据韵母、相邻声调、时长和停顿位置选取参数，“保佑”“老幼”“我又”等词在相似条件下也可能触发修正。设置 `LTVOX_MINI_RESIDUAL03=OFF` 可关闭这项功能。01 和 02 不受该选项影响。[查看适用条件和测试结果](tests/RESULTS.md#03-韵律修正)。

## 串口和播放

串口使用 UART0、115200 波特、8N1 和 UTF-8 编码。看到 `READY` 后可发送一行文本。

```text
[01]Good morning,早上好。[02]今天重庆多云。[03]我是你的AI助理。
```

单独发送 `[01]`、`[02]` 或 `[03]` 设置后续默认声线。行内标签只影响本次合成，也可用中文方括号，如 `【03】`。另有[三人对话](examples/dialogue.txt)和[重庆天气示例](examples/weather.txt)。

| 命令 | 用途 |
|---|---|
| `/demo` | 朗读三声线示例 |
| `/bench` | 静默合成同一句，输出采样点数、CRC32、首帧、耗时、RTF 和堆栈信息 |
| `/speed 110` | 后续文本改用 1.1 倍语速，范围 50 到 200，默认 100 |
| `/stop` | 在合成过程中请求停止 |
| `/read N`、`/test N` | 分块接收 N 个 UTF-8 字节，前者播放，后者静默 |

单次输入上限 4096 字节。长文本建议使用分块命令。发送命令和换行后，每次收到 `PULL k`，发送恰好 k 个原始字节，无额外换行。每块至多 96 字节。等到下一个 `READY` 再开始新任务。

播放使用 32 KiB PCM 环形缓冲区和三个 128 点 DMA 描述符。首段预填 2560 点，根据首帧耗时上调至多 9728 点。播放结束后保持零 PCM 输出。GPIO10 为数字 PDM 信号，接外部低通滤波和功放。默认整数分频的理论播放采样率约为 24,038 Hz。合成与 RTF 统计均以标称 24,000 Hz 为准。

`first_us` 从进入合成到第一次 PCM 回调。`PLAY start_us` 记录数字播放启动时刻，不包含外接功放的声学延迟。`synth_us` 扣除等待环形缓冲区可写的时间。`rtf_x10000` 除以 10000 得到 RTF。`underrun` 是欠载补零的采样点数。

## 英文与数字读法

C3 与 S3 共用英文拼写转音素模块 LtG2P。程序先匹配技术词、缩写和常用词，再用基于 CMUdict 训练的预测表处理其余单词。遇到品牌、罕见姓氏或同形异音词，建议在实际播报的句子里试听。

`Wi-Fi`、`WiFi` 和 `Wi‑Fi` 统一读音。独立的 `Mini` 与产品名中的 Mini 都读 /ˈmɪni/。`LtVoxMini` 与 `LtVox Mini` 使用相同的音素序列。设备词、技术词及缩写的规则见[英文前端说明](tools/g2p/README.md)。

英文品牌按词匹配。`AMD`、`amd`、`Amd`、`ＡＭＤ` 和 `A.M.D.` 都读 A M D。IBM、HP、MSI、CPU、GPU、RTX 逐字母读，Intel、NVIDIA、Ryzen、Sony、Lenovo、Qualcomm 等按整词读。支持 `AMD’s` 和 `GPUs`。可直接试这句。

```text
[02]这台电脑用的是 AMD Ryzen 处理器，显卡是 NVIDIA GeForce RTX 4060。
```

在含常见功能词的纯英文句中，数字可自动按英语读。例如 `The battery is 19 percent.` 中的 19 读 nineteen。短型号、孤立数字或中英混读时，可用 `[*us]` 指定整句优先按英语读，也可用 `[*en]19` 只指定下一个数字。详见[英文词典和回归测试](tests/RESULTS.md#英文读音)。

用 `[02]手机号是13800138000。` 可试听末尾连零的节奏。中文模式识别出手机号后，按 3–4–4 分组连续播报。组间、相邻重复数字之间和国家码之后都不会自动增加停顿。输入逗号、顿号等标点可明确指定停顿。普通数值、强制逐位读和英语数字各有独立规则。详见[手机节奏测试](tests/RESULTS.md#手机号节奏)。

## 实板性能

ESP32-C3 单核 160 MHz、4 MiB QIO 80 MHz Flash，运行默认 GPIO10 PDM 固件。板上静默合成 262 条输入，用 241.00 秒生成 830.42 秒音频，约为实时速度的 **3.45 倍**。每条的采样点数和 CRC32 都与 C3 参考输出一致。

| 板上测量 | 加权 RTF | 首帧均值 | 首帧 P95 |
|---|---:|---:|---:|
| 全部 262 项 | **0.29022** | **36.94 ms** | 40.13 ms |
| 其中 257 项原速 | 0.29030 | 36.96 ms | 40.17 ms |
| 12 份代表稿各测 4 次 | 0.29208 | 38.38 ms | 55.62 ms |

首帧从板上收齐文本开始，计到回调收到首批 256 个采样点。用 `[02]你好，Hello.` 单次测试 GPIO10 PDM 播放，首帧为 34.56 ms，程序记录的起播时间为 57.92 ms，欠载为 0 点。该时间不含串口收文、音频外设初始化和扬声器延迟。

默认配置和省 SRAM 配置还各通过 262 项 QEMU 功能测试。详见[实板结果、内存与复测方法](tests/RESULTS.md)和 [ltvox_mini 组件说明](components/ltvox_mini/README.md)。

## 本地打包

在 C3 工程目录运行以下命令。ZIP 默认写入该目录下的 `Releases/`。可用 `--output-dir` 指定输出目录。

| 命令 | 生成的文件 |
|---|---|
| `python tools/package.py` | `LtVoxMini-C3.zip` 和 `ltvox-mini-esp32c3-component.zip` |
| `python tools/package.py --component-only` | `ltvox-mini-esp32c3-component.zip` |
| `python tools/package.py --firmware` | 工程包、组件包和 `LtVoxMini-C3-PDM.zip` |

生成固件包前，先用默认配置完成构建。若构建目录不在 `build/`，用 `--build-dir` 指定目录。
