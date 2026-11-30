# Primordialis 简体中文汉化 (PrimordialisZH)

《Primordialis》简体中文模组，基于 `u0068-Nucleus` 加载器运行。

> **版本要求：仅适用于 Steam 测试版（Beta 分支）**  
> 目前游戏更新集中在测试分支，本汉化补丁基于 Steam 测试版制作（当前适配 `v0.2 beta.7`，支持 AVX / SSE3），**不适用于默认正式版**。安装前请在 Steam 库中右键 **Primordialis -> 属性 -> 测试版 -> 参与测试**，切换至测试分支并更新游戏；在未适配的游戏版本上模组会自动回退为英文原版以防崩溃。

## 主要特性

- **文本与键位汉化**：包含标准版中文译文，并对游戏内硬编码的键位名称进行了汉化；未翻译条目自动回退显示英文原文。
- **中文排版优化**：内置思源黑体（Semibold），支持中文自动换行与标点避头尾。
- **版本安全保护**：启动时自动校验游戏版本，遇到未适配的更新或异常时安全回退至原版文本路径，避免引发崩溃。

## 安装与启动

### 使用 Gale 模组管理器（推荐）

1. 在 Gale 中安装本模组（会自动关联安装前置依赖 `u0068-Nucleus`）并启用。
2. 直接通过 Gale 启动游戏即可。

### 手动安装

1. 下载 `u0068-Nucleus` 与本模组，解压至游戏根目录下的 `mods\` 文件夹：
   ```text
   <游戏目录>\mods\
     ├── u0068-Nucleus\Nucleus.dll
     └── PrimordialisZH\   (包含 PrimordialisZH.dll、fonts\、translations\ 等文件)
   ```
2. 任选以下一种方式启动：
   - **Steam 启动选项**：右键游戏 **属性 -> 通用 -> 启动选项**，填入：
     ```text
     --customdll mods\u0068-Nucleus\Nucleus.dll
     ```
   - **本地 `.bat` 启动**：在游戏根目录新建 `.bat` 脚本并运行（自动适配 AVX / SSE3 并保留 Steam 创意工坊支持；未运行 Steam 时会自动降级为离线模式，亦可追加 `--steamless`）：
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

## 可选设置与排查

以下配置文件建议放在 `<Gale Profile 或游戏目录>\config\PrimordialisZH\` 下，避免更新模组时被覆盖：

- **调整字号**：新建 `font_scale.txt`，写入 `0.50`–`2.00` 之间的数值（默认为 `1.10`）。
- **补充生僻字**：字库未收录的汉字会显示为 `?`，可新建 `extra_chars.txt`（UTF-8 编码）写入需要额外收录的字符。
- **手动启停**：手动安装玩家可在关闭游戏后，于模组目录运行 `powershell -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 disable`（或 `enable` / `status`）快速切换状态。
- **问题排查**：若汉化未生效，请先确认 Steam 游戏已切换至测试版分支，并可查看模组目录下的 `PrimordialisZH.log` 获取加载日志。

## 源码与问题反馈

- GitHub 仓库：https://github.com/wdsjjszr/Primordialis-ZH
