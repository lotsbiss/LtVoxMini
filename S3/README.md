# LtVoxMini · ESP32-S3

LtVoxMini 在 ESP32-S3 上离线合成中英文语音，支持中英混读、多音字注音和三条声线切换，输出原生 24 kHz 单声道 PCM16。

从项目的 **Releases** 下载双平台源码 `LtVoxMini.zip`、S3 工程 `LtVoxMini-S3.zip` 或独立组件 `ltvox-mini-esp32s3-component.zip`。

## 快速开始

在 ESP-IDF 6.1 终端进入双平台源码的 `S3/` 或单平台源码包的 `LtVoxMini-S3/`。默认构建目标为 ESP32-S3，单核 240 MHz、4 MB Flash、纯片内 SRAM。

```sh
idf.py build
```

也可在双平台源码根目录执行 `idf.py -C S3 build`。应用镜像位于 S3 工程的 `build/LtVoxMini.bin`。示例通过回调核对输出，不驱动扬声器。实板测试条件见[测试说明](tests/board/PROFILE.md)。

**试听**　打开[在线试音室](https://lotsbiss.github.io/LtVoxMini/)，或用浏览器打开随源码提供的[离线试听页](dist/LtVoxMini-S3.html)。双平台包中的路径为 `S3/dist/LtVoxMini-S3.html`，S3 单平台包中的路径为 `dist/LtVoxMini-S3.html`。默认使用 02 声线。网页支持边听边调语速、音调和停顿，按最后的设置导出整篇 WAV。操作和重建步骤见[网页说明](web/README.md)。

**接入已有项目**　复制 [components/ltvox_mini](components/ltvox_mini) 到目标工程的 `components/` 下，把 `ltvox_mini` 加进调用方的 `PRIV_REQUIRES`。详见[组件说明](components/ltvox_mini/README.md)和[公共头文件](components/ltvox_mini/include/ltvox_mini.h)。

## 声线与合成

默认声线为 02。三条声线共用 69,200 B 的声学主干，`models/fast/` 下的 `01.lva`、`02.lva`、`03.lva` 各占 12,080 B。主干与三份声线参数合计 **105,440 B（约 103 KiB）**，不含词典和另行编译的参数。

`models/voice.s64`（S66F 格式）包含共享声学主干、中文词典和音素映射等数据，共 114,100 B。该文件与三份 `.lva` 文件合计 **150,340 B**。补帧网络和 03 声调修正参数另计入组件 Flash。

组件使用浮点时序卷积，每个音素至少预测一次，补齐相邻预测之间的控制帧，每 256 个采样点更新一次声码器。默认启用 S3 的 128 位向量运算，也可使用便携标量 C 内核，合成流程相同。

每条声线默认配备独立的 16 通道补帧网络。切换声线时，组件同时选择相应的声线参数和补帧网络。网络只校正相邻预测点之间的清浊、谐波和噪声控制量，不改变预测点的数值、基频、音素时长或播放速度。声码器用 256 点逆 FFT 合并谐波和噪声，通过双缓冲保存相邻波表，用短窗衔接噪声。

03 声线默认启用声调修正，用于缓解“左右”等词末尾的四声上扬。修正依据音素、声调、相邻音和时长判断，作用于三声之后的零声母 `iou4`，且后续须为边界或没有普通话声调。它也可能影响同音同调组合。实际听感与文本、声线和语速有关。

### 构建选项

| 配置 | 默认 | 作用 |
|---|---|---|
| `LTVOX_MINI_S3_OPT` | ON | 启用 S3 向量加速。设为 OFF 时使用便携标量 C 实现。 |
| `LTVOX_MINI_MIDPOINT` | ON | 使用各声线的补帧网络。设为 OFF 时用线性插值补帧。 |
| `LTVOX_MINI_RESIDUAL03` | ON | 启用 03 声调修正，不影响 01 和 02。 |
| `LTVOX_MINI_BATCH_FRAMES` | 8 | 向量内核每批处理 1 至 8 个相邻预测，标量实现固定为 1。 |
| `LTVOX_MINI_FLASH_LOOKUP` | ON | 向量内核使用 `fast_tables.py` 在构建时生成的反量化比例、时序系数和旋转因子表。设为 OFF 可节省查表空间。 |
| `LTVOX_MINI_INTERNAL_BAND_CACHE` | OFF | 向量内核使用 PSRAM 时，设为 ON 可将频带权重缓存放在片内 SRAM。 |

ESP-IDF 会缓存 CMake 选项。可在工程根目录用独立的构建目录分别验证两种内核。

- 默认向量加速用 `idf.py build`。
- 便携标量实现用 `idf.py -B build_scalar -DLTVOX_MINI_S3_OPT=OFF build`。

离线试听页和实板参考数据使用默认的补帧与声调修正设置。关闭补帧网络或 03 声调修正可能改变 PCM 校验值。构建时使用 ESP-IDF 自带的 Python 环境，设备运行时无需 Python 或外部模型服务。

## 英文读音

`ltg2p` 内核使用 CMUdict 训练的 12,284 B 只读数据。技术词、常用纠音词和缩写优先，未命中时由 C 代码按字母和上下文预测音素与重音。英文预测器独立于声学模型与声线适配器。生词、人名、借词和同形异音词可能读错。

常用、必需和设备词三份输入分别有 5,383、125 和 298 项，去掉预测器可直接给出相同音素的词后，保留 1,954 项，共 25,844 B。291 个技术词表条目含 26 个字母，另有 194 个不区分大小写和 52 个仅大写生效的拼读项。主表、拼读与音素映射计 4,250 B，13 个别名的指针和字符串另占 52 和 93 B。合计 4,395 B 为字符串合并和链接对齐前的数据量。实际占用已计入组件 Flash。

- `AMD`、`amd`、`Amd`、`ＡＭＤ` 和 `A.M.D.` 均按三个字母读。可用“我用 AMD 处理器”和“我用 A M D 处理器”试听。`AMD64` 按 A M D sixty four 读。
- `IBM`、`HP`、`MSI`、`CPU`、`GPU` 等按字母读。`Ryzen`、`Sony`、`NVIDIA`、`Lenovo`、`GeForce`、`ASUS` 等按整词读。ASUS 使用 ay-SOOS。支持 `AMD's`、`Sony’s` 及 `CPUs` 等词尾。
- `Wi-Fi`、`Wi‑Fi`、`Ｗｉ－Ｆｉ` 和 `WiFi` 使用同一个技术词读音。设备提示词表覆盖常见的电源、充电和音量提示。
- `A M D` 中 A 读字母名，`a computer` 中 a 使用弱读。设备提示语优先将 `minute` 读作时间单位，将 `invalid` 读作“无效”。未收录的单词交给生词预测器。
- 点分缩写按字母合并。域名若含多个单字母层级，例如 `a.b.c.net`，开头可能读成 A B C。需要逐点朗读时可显式写成 `A dot B dot C dot net`。
- 普通话 11 位手机号按 3-4-4 分组逐位朗读。国家码、分组和重复数字之间的自动分隔只提供上下文，不产生额外的停顿帧。手写标点、普通数值、强制逐位读和英文数字各按相应规则处理。
- 中英混读时可用 `[*us]AMD Ryzen 7` 让数字按英语朗读。

完整工程附带[英文预测器复现说明](tools/g2p/README.md)和可编辑词表 [tools/technical_en.tsv](tools/technical_en.tsv)。改动后运行 `python tools/technical_en.py` 重建组件词表，再重新编译固件和离线页。仅接入组件无需运行生成器。缩写在生成脚本中维护，匹配逻辑见 [tech.inc](components/ltvox_mini/src/core/tech.inc)。

## 朗读控制

可在同一行里调节语速、音调和停顿。例如 `[02][s12][t4][p7]请慢走，注意脚下。[r]欢迎下次光临。`。复位后保留声线，恢复本次请求的初始语速、音调和停顿。详见[组件的行内调节说明](components/ltvox_mini/README.md#行内调节)。

下表中的读音标记使用一个星号。语言优先级默认偏中文，纯英文句子可自动识别。语言切换可跨分段和声线，下一次合成请求恢复默认。数字标签仅覆盖紧随的一个数字，拼音标签只覆盖紧随的一个汉字。

| 输入 | 读法 |
|---|---|
| `[*cn]32`、`[*en]10`、`[*num]0032` | 三十二、ten、零零三二 |
| `[*us]32，[*zh]32` | thirty two、三十二 |
| `银[*py=hang2]行`、`[*py=bei1]背包` | háng、bēi。音调写 1 至 5，5 表示轻声，ü 可写 v。指定音调保留原调。 |
| `FF261213264865`、`YY/T 1291` | 字母拼读，编号按中文逐位读。英文优先可用 `[*us]`。 |

注音与目标字中间不要插空格。换声线请把声线标记放在整组数字或注音标签之前。示例 `[01][*us]10 [02][*zh]32，重[*py=qing4]庆。`

输入 UTF-8 文本，分帧输出 24 kHz 单声道 PCM16。默认使用 02 声线，可调用 `ltvox_mini_say_voice()` 选择声线，或在文本里使用 `[01]`、`[02]` 和 `[03]` 切换。

[最小示例](main/main.c)将“你好，Hello.”的合成结果送到校验回调，不驱动扬声器。向量与标量内核在默认补帧和声调设置下均输出 26,880 个采样点，CRC32 为 `3b15aafc`，成功时打印 `MINI EXAMPLE PASS`。将回调替换为自己的播放接口即可接入音频设备。

## 资源占用

构建环境为 ESP-IDF 6.1，ESP32-S3 单核 240 MHz。下表根据最小示例的链接表和应用镜像统计，单位为字节。向量内核批宽为 8，启用 Flash 查表。两种内核都启用补帧网络和 03 声调修正。

| 内核 | 组件 Flash | 最小应用镜像 | 组件片内静态量 |
|---|---:|---:|---:|
| S3 向量 | 348,243 | 490,096 | 15,282 |
| 便携标量 | 322,138 | 464,080 | 4,397 |

默认组件的 Flash 包含映射代码 60,409 B、映射只读数据 272,585 B 和片内指令的装载副本 15,249 B。片内静态量含片内指令和 33 B BSS。运行时还要预留合成工作区、任务栈、播放缓冲和宿主应用所用空间。应用镜像包括系统和示例代码。不同宿主的编译配置、对齐和链接布局会影响具体数值。

独立 C++ 接入测试使用 Xtensa QEMU 和纯 SRAM 配置。下表列出初始化时两种任务配置的片内堆占用增量。

| 内核 | 独立任务 | 复用调用方任务 |
|---|---:|---:|
| S3 向量、便携标量 | 71,968 B | 59,400 B |

独立任务的开销包括 12 KiB 栈和相关分配。复用调用方任务时，需给该任务预留足够的栈空间。实板使用片内 SRAM 时测得相同的初始化增量。切换到 PSRAM 后，独立任务占用片内堆 12,568 B，复用调用方任务时没有测得新增的片内堆分配，两种方式都另占片外堆 90,572 B。

### 单核实板性能

ESP32-S3 N16R8，CPU0 单核 240 MHz，Flash 80 MHz，外部工作区使用八线 PSRAM 80 MHz。四种配置使用相同的 262 条输入，保持默认向量内核、批宽 8、32 KiB 数据缓存、32 B 缓存行及 100 Hz 系统节拍。

| Flash / 工作区 | 加权 RTF | 首帧均值 | 首帧 P95 | 初始化片内堆 | 初始化片外堆 |
|---|---:|---:|---:|---:|---:|
| DIO / SRAM（默认） | 0.11142 | 17.99 ms | 19.51 ms | 71,968 B | 0 B |
| DIO / PSRAM | 0.14680 | 18.25 ms | 20.08 ms | 12,568 B | 90,572 B |
| QIO / SRAM | **0.09623** | **14.92 ms** | 16.13 ms | 71,968 B | 0 B |
| QIO / PSRAM | 0.12417 | 15.58 ms | 16.92 ms | 12,568 B | 90,572 B |

默认配置用 92.53 秒生成 830.49 秒音频，合成速度约为实时播放的 8.98 倍。RTF 为合成总用时除以音频总时长。首帧从调用合成接口计到回调收到第一块 256 点 PCM。计时包含处理文本、任务调度和 PCM 回调校验，不含串口传输和播放。

每组共 302 次合成，包含 262 条主测试、36 条追加复测和 4 次三声线短文。默认配置另测 61 组、共 241 次行内调节。所有结果的采样点数和 CRC32 均与对应的 S3 参考音频相符。

[测试条件与结果](tests/board/PROFILE.md) · [标签实测](tests/board/s3-controls.csv) · [02 声线逐句音质评分](tests/board/quality-independent.csv) · [验证结果](tests/board/validation.txt)

## 本地验证与打包

先在 S3 工程目录构建默认固件。只需打包时，直接运行 `python tools/package.py` 即可将 `dist/LtVoxMini-S3.html` 一并打入工程包。若要验证固件和独立组件，可按以下顺序操作。

```sh
python tools/qemu_app.py build
python tools/test_math.py
python tools/package.py
python tools/test_component.py
python tools/test_component.py --psram
python tools/test_component.py --no-midpoint
python tools/test_component.py --scalar
```

- 源码已包含离线试听页。若修改了声学参数或合成代码，请在打包前运行 `python web/build.py` 和 `node web/verify.cjs`，重建并核对网页输出。
- `test_math.py` 以临时工程验证 Xtensa 向量和定点边界。仿真需要 ESP-IDF 环境中提供的 `qemu-system-xtensa`。上述回归命令只使用本地模拟器，不访问串口。
- `tools/package.py` 默认将 ZIP 写入 S3 工程下的 `Releases/`。`LtVoxMini-S3.zip` 包含示例、组件、测试源码和离线试听页。`ltvox-mini-esp32s3-component.zip` 只含 `ltvox_mini/`，可直接解压到目标工程的 `components/`。
- 要自定义输出目录，可运行 `python tools/package.py --output-dir build/packages`。测试时指定组件包路径，例如 `python tools/test_component.py --zip build/packages/ltvox-mini-esp32s3-component.zip`。
- [独立 C++ 测试工程](tests/consumer)核对 14 组固定 PCM 参考，覆盖三声线切换、03 句尾、长文本分段、回调中止、重入、非法输入、语速边界和任务复用。行内调节另有 13 组配对校验和 12 项行为检查，含跨块长稿、参数复位、停顿取整和取消后恢复。`--scalar`、`--no-midpoint` 与 `--psram` 可组合使用。仿真 PSRAM 采用四线配置，实板应按模组选型。
- 模型、语言数据与第三方许可范围见[来源说明](components/ltvox_mini/licenses/ORIGIN.md)。
