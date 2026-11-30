# PrimordialisZH

《Primordialis》简体中文汉化模组，基于 `u0068-Nucleus` 加载器运行。

> **版本要求：仅适用于 Steam 测试版（Beta 分支）**  
> 目前游戏更新集中在测试分支，本汉化补丁基于 Steam 测试版制作（当前适配 `v0.2 beta.7`），**不适用于默认正式版**。使用前请在 Steam 库中右键 **Primordialis -> 属性 -> 测试版 -> 参与测试**，切换至测试分支并更新游戏；在默认正式版或其他未验证版本上运行时，模组会自动回退至英文原版以避免崩溃。

## 功能与特性

- **译文合并与回退**：启动时以游戏原版英文表为底表合并中文 TSV（输出至 `translations/merged_runtime.tsv`），缺译条目自动保留英文原文；同时汉化游戏内硬编码的键位名称。当前发布标准版译文，详细版暂缓更新（已预留版本切换接口）。
- **中文字体渲染**：基于 Source Han Sans SC Semibold（字重 600，派生字体名 `Primordialis Sans`，遵循 SIL OFL 1.1）动态生成 `8192×4096` 单通道 R8 字形图集（显存占用 32 MiB），单图集最多支持 1,985 个字符（95 个可打印 ASCII 字符 + 1,890 个非 ASCII 字符）。
- **中文排版适配**：支持中日韩字符间自动软换行与基础标点避头尾处理。
- **版本安全回退**：启动时校验游戏二进制签名（适配 `v0.2 beta.7` 的 AVX / SSE3 构建），遇到未验证的游戏版本或初始化异常时自动回退至原版文本路径，避免崩溃。

## 安装与启动

本模组依赖 `u0068-Nucleus`（1.0.5+）。Nucleus 优先读取启动参数指定 profile 目录下的 `mods/`，未指定时读取游戏根目录的 `mods/`。详细步骤亦可参考发行包内的 [package/README.md](package/README.md)。

### 方式一：Gale 模组管理器（推荐）

1. 在 Gale 中安装并启用前置模组 `u0068-Nucleus`。
2. 导入或安装 `PrimordialisZH` 并启用，直接通过 Gale 启动游戏。

### 方式二：手动安装 + Steam 启动选项

1. 将加载器与本模组解压至游戏根目录的 `mods\` 文件夹：
   ```text
   <游戏目录>\mods\
     ├── u0068-Nucleus\
     │   └── Nucleus.dll
     └── PrimordialisZH\
         ├── manifest.json
         ├── PrimordialisZH.dll
         ├── primordialis-zh.ps1
         ├── fonts\SourceHanSansSC-Semibold.ttf
         └── translations\translations_zh_CN.tsv
   ```
2. 在 Steam 库中右键 **Primordialis -> 属性 -> 通用 -> 启动选项**，填入：
   ```text
   --customdll mods\u0068-Nucleus\Nucleus.dll
   ```
3. 从 Steam 启动游戏。

### 方式三：手动安装 + 本地批处理启动

按「方式二」放置文件后，在游戏根目录新建 `.bat` 文件并写入：

```bat
@echo off
setlocal
cd /d "%~dp0"
set "SteamAppId=3011360"
set "SteamGameId=3011360"
if exist "primordialis_version_selector.exe" (
    start "" "primordialis_version_selector.exe" --customdll "mods\u0068-Nucleus\Nucleus.dll" %*
) else (
    start "" "primordialis.exe" --customdll "mods\u0068-Nucleus\Nucleus.dll" %*
)
```

- `SteamAppId=3011360` 用于向 `steam_api64.dll` 声明当前游戏 AppID，避免触发 Steam 自定义参数确认弹窗与首个终端进程残留，同时完整保留创意工坊等 Steam 功能（未启动 Steam 时会自动降级为离线模式）。
- `primordialis_version_selector.exe` 会根据 CPU 自动选择 AVX 或 SSE3 构建并同步 `primordialis.exe`；若使用不含该选择器的独立副本，不支持 AVX 的 CPU 请将回退分支中的 `primordialis.exe` 改为 `primordialis_sse3.exe`（亦可按需追加 `--steamless`）。

## 管理与可选配置

### 快速启停（手动安装）

关闭游戏后，可在 `mods\PrimordialisZH` 目录执行脚本检查资源完整性或切换启用状态：

```powershell
pwsh -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 status   # 查看状态（可用参数：status / enable / disable）
```

### 可选配置文件

配置文件优先从 `<profile或游戏目录>\config\PrimordialisZH\` 读取（避免模组更新时被覆盖），不存在时回退至模组目录内对应路径：

| 配置项 | 路径（优先 `config\PrimordialisZH\`） | 说明 |
| :--- | :--- | :--- |
| 字号缩放 | `font_scale.txt`（回退：`fonts\font_scale.txt`） | 填入 `0.50`–`2.00` 的数值，默认 `1.10` |
| 补充字符 | `extra_chars.txt`（回退：`translations\extra_chars.txt`） | 写入需额外收录的 UTF-8 字符（受字符容量上限约束） |
| 运行日志 | `<模组目录>\PrimordialisZH.log` | 记录加载状态、图集信息与异常原因，供故障排查 |

### 已知限制

- 字库未收录的汉字显示为 `?`；未收录的拉丁扩展字母会尽量回退为基本 ASCII 字母。
- 游戏原生文本引擎在部分换行位置会丢弃半角括号和句点，长译文中建议使用全角括号或 `【…】`。

## 构建与开发

环境要求：支持 C++20 的 MinGW-w64 `g++`、CMake 3.20+（可选）、Python 3。单头文件依赖 `stb_truetype` 已内置于 `third_party/stb/`，游戏二进制交互结构定义于 `src/game_abi.hpp`，仅链接系统库 `user32` 与 `opengl32`。字体桥接原理见 [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)。

### 一键构建与打包发布

编译 Release DLL，运行 7 组 C++ 单元测试、启停脚本测试、字体容量预检与译文 Lint，并生成 `build/PrimordialisZH-<版本>.zip`：

```powershell
pwsh -ExecutionPolicy Bypass -File .\tools\build_release.ps1
```

### CMake 构建与测试

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### 维护与预检工具

```powershell
# 扫描翻译表字符集与槽位占用（也可直接用 g++ 编译 tools/charset_scan.cpp）
.\build\charset_scan.exe translations\translations_zh_CN.tsv

# 检查字体缺字、UV 对齐后的单图集容量与 advance 分组（可选 --scale、--extra）
.\build\font_probe.exe fonts\SourceHanSansSC-Semibold.ttf 24 30 60 120 -- translations\translations_zh_CN.tsv

# 游戏更新后核对新版 AVX/SSE3 二进制符号与反汇编假设
python -X utf8 tools\verify_game_build.py --game-dir "<Primordialis 游戏目录>"

# 游戏更新后用新版英文表刷新译文校验基线（仅记录键名、行哈希与占位符，不含英文原文）
python -X utf8 tools\tsv_lint.py --english "<Primordialis 游戏目录>\data\translations.tsv" --write-baseline translations\en_baseline_meta.tsv

# 如需从官方可变字体（需自行放入 fonts\SourceHanSansSC-VF.ttf）重新生成静态 Semibold 字体并按 OFL-1.1 重命名
uvx --from fonttools fonttools varLib.instancer fonts\SourceHanSansSC-VF.ttf wght=600 --static --output fonts\SourceHanSansSC-Semibold.ttf
uv run --with fonttools python tools\rename_static_font.py fonts\SourceHanSansSC-Semibold.ttf
```

## 目录结构

- `src/`：UTF-8 解码、字符集收集、字形槽位与双字节 Token 映射、图集重排、ABI 结构及运行时 Hook 实现
- `package/`：发行包模板元数据（`manifest.json`、`icon.png`、[说明文档](package/README.md)）与启停控制脚本
- `translations/`：中文译文表（`translations_zh_CN.tsv`）与英文键名/占位符哈希基线（`en_baseline_meta.tsv`）
- `fonts/`：运行时静态字体（`SourceHanSansSC-Semibold.ttf`）及 SIL OFL 1.1 许可证
- `tools/`：Release 打包、译文 Lint、字体重命名、字符集/图集预检与游戏版本核对脚本
- `tests/`：字符集、字形映射、双字节绘制/测宽模型、图集对齐与启停脚本测试
- `docs/`：字体桥接架构文档（[ARCHITECTURE.md](docs/ARCHITECTURE.md)）

## 致谢与第三方声明

- 模组运行时基于社区加载器 [Nucleus](https://github.com/u0068/PrimordialisSDK)（`u0068-Nucleus`）加载与注册符号 Hook。
- `third_party/stb/imstb_truetype.h`：基于 `stb_truetype`（Public Domain / MIT）。
- `fonts/SourceHanSansSC-Semibold.ttf`：派生自思源黑体 Source Han Sans SC（遵循 [SIL Open Font License 1.1](fonts/LICENSE-SourceHanSans.txt)，修改版字体族名已重命名为 `Primordialis Sans`）。
