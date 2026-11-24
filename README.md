# PrimordialisZH

Primordialis 简体中文模组。Nucleus 加载 DLL 后，模组将 UTF-8 中文 TSV 与游戏英文表合并：中文条目覆盖英文，缺译项保留原文。字体初始化时用 Source Han Sans SC Semibold（字重 600）生成一张 `8192×4096` R8 图集，占用 32 MiB GPU 显存。遇到中日韩文字时会在字素间增加零宽换行点，使长句可以按字符换行。当前字体与 advance 分组下最多支持 1,985 个字符（95 个可打印 ASCII 字符和 1,890 个非 ASCII 字符）。仅当前已分析的 beta.7 AVX/SSE3 build 会安装 hooks；其他版本保留游戏原路径。

## 模组目录

Nucleus 会从启动参数给出的 profile 目录读取 `mods/`。没有 profile 参数时回退到游戏根目录。因此直接测试时，将 `Nucleus.dll` 放在 `mods/u0068-Nucleus/`，并把本项目的包内容放在 `mods/PrimordialisZH/`。通过 Gale 使用时，两者位于所选 profile 的 `mods/` 下。

发布包当前只提供标准版译文。详细版译文暂缓更新；运行时保留版本选择接口，待详细版完成后再发布选择配置。

启动时，模组以游戏英文 translations.tsv 为底表，将所选中文 TSV 按键合并后交给游戏原生 load_translations 解析：中文译文覆盖同名英文项，缺译项保留原版英文。生成文件为 translations/merged_runtime.tsv。

## 扫描翻译表

```powershell
g++ -std=c++20 -Isrc src/charset.cpp src/glyph_map.cpp tools/charset_scan.cpp -o charset_scan.exe
.\charset_scan.exe translations\translations_zh_CN.tsv
```

使用 CMake 3.20+ 时可构建 Release DLL、工具并运行六组测试：

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## 检查字体覆盖与单图集容量

`font_probe` 会检查缺字、UV 对齐后的共用图集容量、quad/UV 尺寸和 token advance 分组。使用 CMake 构建后运行：

```powershell
.\build\font_probe.exe fonts\SourceHanSansSC-Semibold.ttf 24 30 60 120 -- translations\translations_zh_CN.tsv
```

## 运行资源

`PrimordialisZH` 模组目录需要包含 DLL、`primordialis-zh.ps1`、`fonts/SourceHanSansSC-Semibold.ttf` 和 `translations/translations_zh_CN.tsv`。`status` 查看启用状态；`disable` 下次启动时停用模组；`enable` 重新启用。修改 DLL 状态前需关闭游戏。PowerShell 直接调用示例：`pwsh -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 status`。`tools/build_release.ps1` 会构建 Release DLL、运行测试与 TSV/font 检查并生成发布 ZIP。

`fonts/SourceHanSansSC-VF.ttf` 是字重源文件。重新生成静态 Semibold 字体后，用 fontTools 将修改版的用户可见字体名改为 `Primordialis Sans`：

```powershell
uvx --from fonttools fonttools varLib.instancer fonts\SourceHanSansSC-VF.ttf wght=600 --static --output fonts\SourceHanSansSC-Semibold.ttf
uv run --with fonttools python tools\rename_static_font.py fonts\SourceHanSansSC-Semibold.ttf
```

## 目录

- `src/`：UTF-8 解码、字符集收集、字形槽位映射、UV 兼容图集重排及 stb_truetype 实现。
- `tests/`：UTF-8 边界、字形槽位、token 编码、游戏字节测宽/双字节绘制模型和图集 UV 对齐测试。
- `tools/`：翻译表 lint、Release 打包、字体重命名与字体/字符集预检工具。
- `translations/`：标准版中文 UTF-8 TSV；来源为本机游戏目录中的 `translations_zh_CN_new.tsv`。`translations_en_source.tsv` 是 beta.7 英文源表基线，不随发布包分发。
- `docs/`：阶段计划、执行记录和本地编译依赖。
