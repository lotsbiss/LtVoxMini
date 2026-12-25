# LtVoxMini / ESP32-C3 组件

将整个 `ltvox_mini` 目录复制到 ESP-IDF 6.1 工程的 `components/` 下，或从项目 **Releases** 下载 `ltvox-mini-esp32c3-component.zip` 并解压到 `components/`。在调用方组件的 `idf_component_register` 中加入 `PRIV_REQUIRES ltvox_mini`。目标选择 `esp32c3`。模型在构建时由汇编器直接嵌入 Flash。无需 PSRAM 或额外生成步骤。

## 同步接口

```c
#include "ltvox_mini.h"

static esp_err_t accept_pcm(void *user, const int16_t *pcm, size_t count)
{
    // 示例只做计数。用于异步播放时请在返回前拷贝采样。
    *(size_t *)user += count;
    return ESP_OK;
}

void app_main(void)
{
    size_t samples = 0;
    ESP_ERROR_CHECK(ltvox_mini_init());
    esp_err_t result = ltvox_mini_say(
        "[01]早上好。[02]今天重庆多云。[03]Good morning!",
        1, LTVOX_MINI_SPEED_NORMAL, accept_pcm, &samples);
    ESP_ERROR_CHECK(ltvox_mini_deinit());
    ESP_ERROR_CHECK(result);
}
```

- 建议调用任务使用至少 12 KiB 栈。若直接在 `app_main` 调用，可设置 `CONFIG_ESP_MAIN_TASK_STACK_SIZE=12288`。组件在调用任务执行，不另建任务，不占用音频外设。
- 只支持一个活动实例。重复初始化、并发合成和回调期间重入返回 `ESP_ERR_INVALID_STATE`。可多次调用 `ltvox_mini_say`，用完后 `ltvox_mini_deinit` 释放工作区。
- 输入为以零结尾的 UTF-8。起始声线 1 至 3，行内标签支持 `[01]`、`[02]`、`[03]` 及中文方括号。语速为 Q16，范围 32768 至 131072，原速 65536。
- 回调每次收到 256 个单声道有符号 PCM16 采样点，标称 24 kHz。指针仅在该次回调有效。返回非零错误码会取消合成并向上传递该错误。
- 长文本依据标点和可用边界切段，单段有 1024 字节、192 个连续汉字和 384 个音素 ID 的内部限制。无法安全切分时返回长度错误。可能已有前段通过回调送出。

## 英文品牌和数字

`AMD`、`amd`、`Amd`、`ＡＭＤ`、`A.M.D.` 都读 A M D，IBM、HP、CPU、GPU、USB 也按字母读。Intel、NVIDIA、Apple、Microsoft、Sony、Ryzen 等按整词读。支持常见缩写的复数、品牌的直引号和弯引号所有格。`can`、`arm`、`us` 等小写单词与全大写缩写的读法不同。

在含常见功能词的纯英文句子里，数字可自动按英语读。遇到独立型号或中英混读时，可用 `[*us]` 或 `[*zh]` 指定语言优先级。要单独指定下一个数字的读法，可写 `[*en]19`、`[*cn]19` 或 `[*num]19`，分别读作 nineteen、十九、一九。

英文单词先按本地产品、缩写、设备和常用词表处理，其余通过从 CMUdict 训练的 LtG2P 预测音素。`Mini` 与 `mini` 的读法相同。`LtVox Mini` 和 `LtVoxMini` 使用相同的音素序列。运行时不需要外部词典。品牌地域读法可能不同。点号之间全是单字母时，已知缩写可能被合并，例如 `a.b.c.net` 的前三个字母会连续拼读。遇到网址和同形异音词，建议按实际播报文本试听。

## 构建选项与工作区

| CMake 选项 | 默认值 | 作用 |
|---|---|---|
| `LT_MINI_FAST` | ON | 启用 C3 的 RV32IMC 点积、相位计算与定点优化 |
| `LT_MINI_HOT` | ON | 开启 C3 内核时缓存 31,168 字节频带权重和 12,080 字节当前声线参数 |
| `LT_MINI_DIRECT_PHASE` | OFF | 设为 ON 可从 Flash 直接读相位表，省去 40,960 字节内部堆申请 |
| `LTVOX_MINI_RESIDUAL03` | ON | 仅对 03 启用连读韵律修正 |

默认配置的 `ltvox_mini_context_size()` 为 64,376 字节，`ltvox_mini_phase_size()` 为 40,960 字节。两个数都不包含堆分配器开销。应用还应为分配器、调用栈和外部音频队列预留空间。用 `-DLT_MINI_HOT=OFF -DLT_MINI_DIRECT_PHASE=ON` 可关闭权重缓存和运行时相位表申请，具体上下文大小可通过上述接口查询。Flash 的实际访问代价取决于硬件和固件布局。

### 模型大小

共享声学主干 69,200 B，加上 `models/fast/` 中三份各 12,080 B 的 `.lva` 声线参数，共 **105,440 B（约 103 KiB）**，不含词典和另行编译的参数。

`models/voice.s64` 为 S66F 格式，包含共享声学主干、中文词典和 505 项音素的映射位图等数据，共 114,100 B。该文件与三份 `.lva` 文件合计 **150,340 B**。03 另有 484 B 只读韵律系数。编译进程序的文本规则、数据表和代码另计。

模型和词表来源见[来源与许可说明](licenses/ORIGIN.md)。

## 03 连读

03 声线默认启用连读修正。分类树根据韵母、声调、声母标记、相邻声调和音素时长选择修正参数。在频带分支合并后，模型调整音高、有声强度和部分频谱。每个音素以修正前的首个音高锚点为参考，适应不同的起始声域。

触发条件为无声母的 `iou4`，前接三声、后接边界，例如“左右。”和“保佑。”。句中的“左右转”、前调不同的“向右”和二声的“旅游”不触发修正。语速可能影响时长分组。修正所需的延迟信息只保存在本次调用的栈上，无需单独申请堆内存。设置 `LTVOX_MINI_RESIDUAL03=OFF` 可关闭此功能。01 和 02 声线不使用这项修正。
