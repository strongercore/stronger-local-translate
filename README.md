# Stronger Local Translate（本地离线翻译｜CPU版）

一个面向 Windows 的本地离线英译中桌面翻译工具：  
**C++17 + FLTK 1.4 静态界面 + CTranslate2 / oneDNN / SentencePiece 全静态 CPU 推理 + SQLite 大词典 + Windows SAPI 朗读 + 剪贴板读取 + 双分词模式。**

不依赖 Python 运行时，不依赖网络；模型与词典外置，适合日常阅读、学习文章时快速查词与翻译。

---

## 功能特性

- 本地离线英译中（MarianMT 模型转 CTranslate2，CPU 推理）
- 整段翻译：输入英文 → 输出中文
- 单词列表：翻译后自动切词生成右侧列表，点击查词
- 双分词模式：
  - 模型分词（SentencePiece）
  - 正则分词（`[A-Za-z]+(?:['-][A-Za-z]+)*`）
- 鼠标点击英文原文中的单词 / 光标移动 → 右侧列表自动高亮并朗读、查词
- 词典释义：SQLite 外置 ECDICT 大词典（约 340 万词条），支持词形变体（`phones -> phone`）
- 模型翻译兜底：词典未收录时走 CT2 单字翻译
- 朗读英文：Windows SAPI（`ISpVoice`），支持全文朗读，点击单词可打断全文立刻读新词
- 读剪贴板：一键读取剪贴板英文并翻译
- 清空输入
- 窗口置顶、紧凑布局、暖米纸质护眼配色
- 隐藏滚动条，自定义鼠标滚轮，只滚当前悬停控件，方向与网页一致

---

## 界面截图

![界面截图](docs/screenshot.png)

> 截图位于 `docs/screenshot.png`。

---

## 项目结构（源码）

```text
.
├─ src/
│  ├─ ui.cpp                # 主界面、回调、TTS线程、剪贴板、光标联动
│  ├─ ct2_translate.cpp     # CT2模型加载、整段翻译、spm单词分词
│  ├─ ct2_translate.h
│  ├─ dict_lookup.cpp       # SQLite词典查询、lemma原形回退、格式化
│  └─ dict_lookup.h
├─ scripts/
│  └─ build_dict.py         # ECDICT CSV -> SQLite dict.db
├─ docs/
│  └─ screenshot.png
├─ README.md
├─ LICENSE
└─ THIRD_PARTY_LICENSES.md
```

---
## 运行目录结构（外置资源）

编译后，`translate.exe` 需与以下资源同级：
```text
translate.exe
model_ct2/
  ├─ model.bin
  ├─ config.json
  ├─ shared_vocabulary.json
  ├─ source.spm
  └─ target.spm
dict.db
libwinpthread-1.dll   # 非 MSYS2 环境运行时需要，放 exe 同级
libgomp-1.dll         # 非 MSYS2 环境运行时需要，放 exe 同级
```

说明：
- `libwinpthread-1.dll`、`libgomp-1.dll` 在目标机器没有 MSYS2/相应 PATH 时需要随 exe 分发，放到 exe 同级即可；其余依赖为 Windows 系统自带 DLL。
- 模型和词典不放进仓库，按下方步骤获取/生成。
---

## 环境要求

- Windows 10/11 x64
- **MSYS2 UCRT64**（建议）
- GCC / g++（MinGW-w64，测试通过 GCC 16.2.0）
- CMake >= 3.24（注意 CMake 4.x 老项目兼容参数）
- Ninja
- FLTK 1.4（静态库，`fltk-config --cxxflags` / `--ldstaticflags` 可用）

### MSYS2 常用依赖安装

```bash
pacman -Syu
pacman -S --needed \
  mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-openmp \
  mingw-w64-ucrt-x86_64-protobuf \
  mingw-w64-ucrt-x86_64-abseil-cpp \
  mingw-w64-ucrt-x86_64-sqlite3
```

---

## 依赖源码自行编译说明

本项目的静态依赖库（FLTK 1.4、CTranslate2、oneDNN、SentencePiece）均由**本地源码编译**为静态库，不直接使用来源不明的预编译包，目的是：

- 可控、可复现、可排查；
- 避免 ABI/符号不一致；
- 规避来源不明二进制与版权风险。

建议按官方源码 + 本 README 参数编译并安装到 MSYS2 `/ucrt64`。

### oneDNN（静态）

- 保留 CPU 后端，`WITH_MKL=OFF`、`OPENMP_RUNTIME=COMP`（AMD CPU 也可用）。
- 生成 `libdnnl.a` 安装到 `/ucrt64/lib`。
- 编 CT2 静态前，把动态导入库改名备份，避免链接器优先选 `.dll.a`：

```bash
mv /ucrt64/lib/libdnnl.dll.a /ucrt64/lib/libdnnl.dll.a.bak
```

配置示例：

```bash
cmake .. -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DONEDNN_LIBRARY_TYPE=STATIC \
  -DONEDNN_BUILD_EXAMPLES=OFF \
  -DONEDNN_BUILD_TESTS=OFF \
  -DONEDNN_ENABLE_WORKLOAD=INFERENCE \
  -DONEDNN_BUILD_GRAPH=OFF \
  -DCMAKE_INSTALL_PREFIX=/ucrt64
```

### CTranslate2（静态）

配置示例：

```bash
cmake .. -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/ucrt64 \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DBUILD_SHARED_LIBS=OFF \
  -DBUILD_TESTS=OFF \
  -DBUILD_CLI=OFF \
  -DWITH_DNNL=ON \
  -DWITH_MKL=OFF \
  -DWITH_CUDA=OFF \
  -DWITH_CUDNN=OFF \
  -DWITH_HIP=OFF \
  -DWITH_OPENBLAS=OFF \
  -DWITH_RUY=OFF \
  -DOPENMP_RUNTIME=COMP \
  -DDNNL_LIBRARY=/ucrt64/lib/libdnnl.a \
  -DDNNL_INCLUDE_DIR=/ucrt64/include
```

`cpu_features` 静态库通常在：

```
CTranslate2/build_static/third_party/cpu_features/libcpu_features.a
```

### SentencePiece（静态）

如果在你的 MinGW 编译环境中遇到 `O_NONBLOCK` / `O_CLOEXEC` 未定义报错，可在 abseil 的 `time_zone_info.cc` 临时补宏（**仅在遇到该报错时才需要，不是所有人都要打，避免盲目改源码**）：

```cpp
#if defined(__MINGW32__) || defined(__MINGW64__)
#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#endif
```

建议使用系统 Abseil：

```bash
-DSPM_ABSL_PROVIDER=package \
-DSPM_ENABLE_SHARED=OFF \
-DSPM_BUILD_TEST=OFF \
-DCMAKE_INSTALL_PREFIX=/ucrt64
```

## 模型准备（model_ct2）

翻译模型：Helsinki-NLP Tatoeba-Challenge `eng-zho`（opus-2020-07-17），MarianMT。  
使用 CTranslate2 4.9.4 的 `ct2-transformers-converter` 转为 CTranslate2 格式，仅用于 CPU 离线推理。  
模型支持多类中文变体（普通话、粤语、吴语等），本项目目标为英译简体中文。  
原模型地址：https://object.pouta.csc.fi/Tatoeba-MT-models/eng-zho/opus-2020-07-17.zip

> 注意：该模型原生支持多中文变体，如需要稳定简体中文输出，可按需在输入前追加目标语言标记 `>>cmn_Hans<<`，根据实测结果取舍。

转换后 `model_ct2/` 通常包含：

```text
model_ct2/
  ├─ model.bin
  ├─ config.json
  └─ shared_vocabulary.json
```

还需放入分词模型文件：

```text
source.spm
target.spm
```

这两个文件不是 CT2 转换产物，而是来自转换前的 Marian 模型文件夹或原模型包；需要手动复制进 `model_ct2/`，程序运行时从 `model_ct2/source.spm` 和 `model_ct2/target.spm` 加载。

最终程序加载目录：

```text
model_ct2/
  ├─ model.bin
  ├─ config.json
  ├─ shared_vocabulary.json
  ├─ source.spm
  └─ target.spm
```

推理注意：
- 源端 token 末尾需补 `</s>`
- `beam_size=4`、`max_decoding_length=256`、`no_repeat_ngram_size=3`
- 过滤 `<s>` / `</s>` / `<pad>` 后再用 target.spm 解码

## 词典生成（dict.db）

本工具使用 ECDICT 的 `stardict.csv`（约 232MB，340 万+ 词条，UTF-8）转换为 SQLite。

1. 下载 ECDICT 仓库，获取 `stardict.csv`。
2. 将 `stardict.csv` 放到你准备执行命令的当前目录（例如仓库根目录），运行：

```bash
python scripts/build_dict.py
```

说明：
- 当前脚本固定读取**当前工作目录**下的 `stardict.csv`，并在当前目录输出 `dict.db`。
- 不传参数；如果需要指定其他文件，可自行复制脚本并修改开头 `CSV_PATH` / `DB_PATH`。

3. 将生成的 `dict.db` 放到 `translate.exe` 同级目录。

数据库结构：
- `dict(word, word_lower, word_clean, phonetic, translation, definition, exchange)`
- `lemma(inflected, base_word, type)`，支持变体查原形（如 `phones -> phone`）

查询逻辑：
1. 精确查小写词
2. 查 lemma 找原形
3. 去前导单引号再查
4. 未收录显示“词典未收录”，模型翻译框仍走 CT2

> `dict.db` 较大（约 600MB），外置硬盘即可，SQLite 按需读取，查询仍毫秒级。

---

## 编译命令（Windows MSYS2 UCRT64）

在仓库根目录执行（注意：`-L` 里的 CTranslate2、SentencePiece、cpu_features 路径需按你本机实际编译目录调整）：

```bash
g++ -O2 -std=c++17 \
  src/ui.cpp src/ct2_translate.cpp src/dict_lookup.cpp \
  -o translate.exe \
  $(fltk-config --cxxflags) \
  -I/ucrt64/include \
  -L/home/forge/work/sentencepiece/build/_deps/protobuf-build \
  -L/ucrt64/lib \
  -L/e/msys64/home/forge/work/CTranslate2/build_static/third_party/cpu_features \
  -Wl,--start-group \
  -Wl,-Bstatic \
  $(fltk-config --ldstaticflags) \
  -lsentencepiece \
  -lctranslate2 \
  -lcpu_features \
  -ldnnl \
  -lprotobuf \
  -lutf8_validity \
  -lsqlite3 \
  $(ls /ucrt64/lib/libabsl_*.a | grep -v '\.dll\.a$' | sed 's#.*/lib##; s#\.a$##; s#^#-l#') \
  -Wl,-Bdynamic \
  -Wl,--end-group \
  -fopenmp \
  -static-libgcc -static-libstdc++ \
  -lbcrypt -ldbghelp \
  -lole32 -loleaut32 -luuid -lsapi
```

常见问题：
- `undefined reference to close_dict_db/lookup_dict_word/init_dict_db`  
  → 没把 `dict_lookup.cpp` 加进源文件。
- `undefined reference to GetX86Info`  
  → 缺 `-lcpu_features` 及其 `-L` 路径。
- `LazyString::Init` / `utf8_range_IsValid`  
  → Protobuf 用 SentencePiece 自带那份，补 `-lutf8_validity`。
- SAPI `CLSID_SpVoice` / `IID_ISpVoice`  
  → 补 `-lsapi -lole32 -loleaut32 -luuid`。
- `No SGEMM backend on CPU`  
  → oneDNN 静态后端未正确链接，检查 `-ldnnl` 与 `-DDNNL_LIBRARY`。
- `ISpVoice` 没有 `Cancel()`  
  → 用 `Speak(NULL, SPF_PURGEBEFORESPEAK, NULL)` 清队列，配合异步 `SPF_ASYNC`。

---

## 运行与打包

- 将 `model_ct2/`、`dict.db`、`translate.exe` 放同一目录；若目标机器没有 MSYS2 环境，把 `libwinpthread-1.dll`、`libgomp-1.dll` 放 exe 同级即可。
- 窗口默认置顶。

---

## 已知限制与后续

- 当前 `libwinpthread-1.dll` / `libgomp-1.dll` 在脱离 MSYS2 环境时可能需要随 exe 分发，可后续进一步静态化。
- 词典释义框/单词列表当前左对齐，居中可后续自定义绘制。
- 按钮禁用/恢复、词典音标排版、多 TTS 音色等可作为后续增强。
- 未翻译前不直接点原文查词（定位为阅读翻译辅助，先翻译再联动）。

---

## 开源协议与致谢

本项目代码采用 MIT License（见 `LICENSE`）。

依赖组件协议见 `THIRD_PARTY_LICENSES.md`。

感谢所有开源项目与社区文档；本项目是在本地自用需求驱动下持续迭代完成。