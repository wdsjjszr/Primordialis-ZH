# Primordialis 简体中文

本模组依赖 **Nucleus** 模组加载器（`u0068-Nucleus`），你可以按自己的习惯任选以下三种方式之一安装和启动。

## 安装与启动方式

### 方式一：使用 Gale 模组管理器（推荐）

1. 在 Gale 中为 Primordialis 安装并启用 `u0068-Nucleus`。
2. 在 Gale 中导入本模组压缩包（`PrimordialisZH-*.zip`）并启用。
3. 直接通过 Gale 启动游戏即可。

### 方式二：手动安装 + Steam 启动选项

适合不使用模组管理器、希望直接从 Steam 启动（保留 Steam 创意工坊与成就）的玩家。

1. 分别下载 **Nucleus** 与本汉化模组，解压并按如下目录结构放入 Primordialis 游戏根目录的 `mods\` 文件夹中：

```text
<Primordialis 游戏目录>\
  primordialis.exe
  mods\
    u0068-Nucleus\
      Nucleus.dll
    PrimordialisZH\
      manifest.json
      PrimordialisZH.dll
      primordialis-zh.ps1
      fonts\SourceHanSansSC-Semibold.ttf
      translations\translations_zh_CN.tsv
```

2. 在 Steam 库中右键点击 **Primordialis → 属性 → 通用 → 启动选项**，填入：

```text
--customdll mods\u0068-Nucleus\Nucleus.dll
```

3. 直接从 Steam 点击“开始游戏”即可。

### 方式三：手动安装 + 本地 `.bat` 脚本启动

适合快捷双击启动或在独立/离线副本中运行。

1. 按“方式二”的步骤将 `u0068-Nucleus` 与 `PrimordialisZH` 放入游戏根目录的 `mods\` 文件夹。
2. 在游戏根目录下新建一个文本文件并重命名为 `启动汉化版.bat`（注意显示文件扩展名），写入以下内容并保存：

```bat
@echo off
cd /d "%~dp0"
start "" "primordialis.exe" --customdll "mods\u0068-Nucleus\Nucleus.dll"
```

- 如果你的 CPU 不支持 AVX，请把 `primordialis.exe` 改为 `primordialis_sse3.exe`。
- 如果要在离线或隔离游戏副本中跳过 Steam 启动，可在命令行末尾追加 `--steamless`。
3. 双击 `启动汉化版.bat` 即可启动游戏。

## 启用与停用

手动安装时，可在 `mods\PrimordialisZH` 目录用 PowerShell 检查资源或快速启停（修改前请先关闭游戏）：

```powershell
powershell -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 status
powershell -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 disable
powershell -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 enable
```

## 说明与已知限制

- 译文缺少的条目会自动显示原版英文；当前发布包使用标准版译文，并对游戏内硬编码的键位名称（如鼠标左右键、滚轮、空格、方向键等）一并做了汉化。
- 游戏文本引擎在部分换行位置会丢弃半角括号和句点；长文本里优先使用全角括号与 `【…】`。
- 未收录汉字显示为 `?`；未收录的拉丁扩展字母会尽量回退到 ASCII 字母。如需补充常用字，可在 `config\PrimordialisZH\extra_chars.txt`（或 `translations\extra_chars.txt`）中放入 UTF-8 字符。
- 如需微调字号，可在 `config\PrimordialisZH\font_scale.txt`（或 `fonts\font_scale.txt`）中写入 `0.50`–`2.00` 的数值（默认 `1.10`）。

## 故障排查

查看模组目录中的 `PrimordialisZH.log`。只有 Primordialis beta.7 的 AVX 与 SSE3 build 会默认启用字体桥接；其他 build 保持游戏原有文本路径。
