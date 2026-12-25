# LtVoxMini / ESP32-C3 PDM 示例

此固件适用于配备 4 MiB Flash 的 ESP32-C3，使用 ESP-IDF 6.1 构建，主频为 160 MHz。设备可离线合成三种声线，标称采样率为 24 kHz。GPIO10 输出数字 PDM 信号，播放时需外接低通滤波器和功放。

从项目 **Releases** 下载 `LtVoxMini-C3-PDM.zip`，解压后进入 `LtVoxMini-C3-PDM/`。自行编译可使用 `LtVoxMini-C3.zip` 中的 C3 工程。

## 烧录地址

| 文件 | 示例分区地址 |
|---|---|
| `bootloader/bootloader.bin` | `0x0000` |
| `partition_table/partition-table.bin` | `0x8000` |
| `LtVoxMini.bin` | `0x10000` |

随包的 `flash_args` 列出了引导程序、分区表和应用的完整烧录参数。若只烧录 `LtVoxMini.bin`，请先核对设备的实际应用分区地址、容量和启动配置。

## 串口试用

串口使用 UART0、115200 波特、8N1 和 UTF-8 编码。等待 `READY` 后发送 `/demo` 播放三声线示例，或发送 `/bench` 静默合成并查看计时。`/speed 110` 将后续语速设为 1.1 倍，`/speed 100` 设为原速。也可以直接发送一行带声线标签的文本。

```text
[01]Good morning,早上好。[02]今天重庆多云。[03]我是你的AI助理。
```

03 声线默认启用连读韵律修正，可发送 `[03]左右。` 试听。从源码构建时，设置 `LTVOX_MINI_RESIDUAL03=OFF` 可关闭该修正。

## 验证范围

该镜像在 ESP32-C3 实板和 QEMU 上分别通过 262 项测试，涵盖基本功能、英文、混读和韵律。原速下，`[02]AMD` 和 `[02]A M D` 的输出均为 17,152 个采样点。板上另对 `[02]你好，Hello.` 执行一次 GPIO10 PDM 播放，未发生欠载。完整测试范围见源码中的 `C3/tests/RESULTS.md`。
