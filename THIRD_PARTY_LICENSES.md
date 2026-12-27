# Third-Party Licenses / 第三方组件说明

本项目在编译和运行时使用/依赖以下开源组件，请遵守各自协议：

| 组件 | 用途 | 协议 | 备注 |
|---|---|---|---|
| FLTK 1.4 | GUI 框架 | LGPL v2 with static linking exception | 可静态链接；分发需保留版权/许可说明 |
| CTranslate2 | Transformer CPU 推理 | MIT | |
| oneDNN | CPU 矩阵/推理加速 | Apache-2.0 | |
| SentencePiece | 分词 | Apache-2.0 | |
| Protobuf | SentencePiece 依赖 | BSD-3-Clause | |
| Abseil | 基础库 | Apache-2.0 | |
| SQLite | 本地词典数据库 | Public Domain | |
| ECDICT | 英汉词典数据 | MIT | 通过 `stardict.csv` 生成 `dict.db` |
| Helsinki-NLP Tatoeba-Challenge eng-zho (opus-2020-07-17) | 英译中 MarianMT 模型 | 以原模型发布页协议为准 | 转换为 CTranslate2 格式后用于 CPU 离线推理 |
| Windows SAPI / COM | 本地语音合成 | Windows 内置语音接口，属于系统自带组件，分发遵循微软平台许可 | 非独立第三方开源包，系统调用 |

模型说明：
- 翻译模型：Helsinki-NLP Tatoeba-Challenge `eng-zho`（opus-2020-07-17），MarianMT。
- 使用 CTranslate2 4.9.4 的 `ct2-transformers-converter` 转为 CTranslate2 格式，仅用于 CPU 离线推理。
- 模型支持多类中文变体（普通话、粤语、吴语等），本项目目标为英译简体中文。
- 原模型地址：https://object.pouta.csc.fi/Tatoeba-MT-models/eng-zho/opus-2020-07-17.zip

如果发布可执行文件或镜像，请同时附带本项目 LICENSE 及上述组件的许可声明。