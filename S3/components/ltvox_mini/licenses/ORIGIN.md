# LtVoxMini · ESP32-S3 组件来源与许可

[组件源码](../src) 包含中英文文本前端、声学推理和流式声码器，通过 PCM 接口输出音频。组件采用浮点时序层和定点声码器。

## 语音包与声线

[voice.s64](../models/voice.s64) 采用 S66F 格式，包含 LtVoxMini 的共享声学模型和基础词典。声线 01、02、03 分别使用 [01.lva](../models/fast/01.lva)、[02.lva](../models/fast/02.lva) 和 [03.lva](../models/fast/03.lva)。

- 每条声线都有独立的[补帧参数](../src/core/mid_weights.inc)。[补帧实现](../src/core/midlayer.inc) 根据相邻声学帧预测清浊和谱带。
- [03 声线的声调残差系数](../src/core/lr_data.inc) 根据韵母、声调、邻音和时长调整韵律。该功能默认启用，与补帧功能分别控制。

## 文本前端与许可

中文规范化、上下文规则和多音字处理的来源见 [CN6-NOTICE.txt](CN6-NOTICE.txt)。中文词典数据的许可见 [PYPINYIN.txt](PYPINYIN.txt)。

英文拼写转音素使用本项目的 LtG2P。预测表的数据来源为 Python 包 `cmudict` 1.1.3 随附的 `cmudict.dict`。设备词、常用词和技术词表随组件编译，运行时不依赖 Python。英文词典及派生数据适用 [CMUdict 许可](CMUdict-LICENSE.txt)。

[LtVox 归属声明](LtVox-NOTICE.txt) 列出相关版权和材料来源。其中的 U16 声线、`speech16.lex` 和 PWM/PDM 播放属于上游 LtVox 工程。声明中的 `CMUdict.txt` 对应本目录的 `CMUdict-LICENSE.txt`。

UTMOS22 Strong 和 ERes2Net 用于项目评测，固件和离线网页均不包含这些工具。

随附的 [Apache License, Version 2.0](Apache-2.0.txt) 和各项第三方许可仅适用于相应材料。上游许可不授予音色、录音语料或外部模型的额外再分发权。
