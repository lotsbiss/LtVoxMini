# LtVoxMini · ESP32-C3 组件来源与许可

组件源码位于 `../src/`，包含中英文文本前端、定点声学推理、声码器和流式 PCM 接口。C3 版本参考 LtVoxMini 的 ESP32-S3 实现，时序卷积和计算内核针对 RV32IMC 优化。

## 语音包与声线

源码包中的 `../models/voice.s64` 采用 S66F 格式，包含 LtVoxMini 的共享声学模型和基础词典。声线 01、02、03 分别使用 `../models/fast/01.lva`、`../models/fast/02.lva` 和 `../models/fast/03.lva`。

03 声线的连读韵律系数由 LtVoxMini 项目提供，位于源码包的 `../src/core/lr_data.inc`，独立于声线适配文件。该功能默认启用，可用 `LTVOX_MINI_RESIDUAL03=OFF` 关闭。01 和 02 不使用这组系数。

## 文本前端与许可

中文规范化、上下文规则和多音字处理的来源见 [NOTICE.txt](NOTICE.txt)。中文词典数据的许可见 [PYPINYIN.txt](PYPINYIN.txt)。

英文拼写转音素使用本项目的 LtG2P。预测表的数据来源为 Python 包 `cmudict` 1.1.3 随附的 `cmudict.dict`。三条声线共用发音表、设备词和产品读音规则。英文词典及派生数据适用 [CMUdict 许可](CMUdict-LICENSE.txt)。

[LtVox 归属声明](LtVox-NOTICE.txt) 列出相关版权和材料来源。其中的 U16 声线、串口助手和 `speech16.lex` 属于上游 LtVox 工程。声明中的 `CMUdict.txt` 对应本目录的 `CMUdict-LICENSE.txt`。

ESP32-C3 集成及本地改动采用 [Apache License, Version 2.0](Apache-2.0.txt)。软件许可不授予音色、录音语料或外部模型的额外使用权。
