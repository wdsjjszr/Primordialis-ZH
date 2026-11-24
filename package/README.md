# Primordialis 简体中文

## 安装

使用 Gale 安装此模组，或将整个 `PrimordialisZH` 文件夹放入 Nucleus profile 的 `mods/` 目录。启用 Nucleus 后启动游戏即可。

直接安装时，可用 PowerShell 检查资源：

```powershell
pwsh -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 status
```

## 启用与停用

关闭游戏后，在模组目录运行：

```powershell
pwsh -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 disable
pwsh -ExecutionPolicy Bypass -File .\primordialis-zh.ps1 enable
```

译文缺少的项目会显示游戏英文。当前发布使用标准版译文。

游戏文本引擎在部分换行位置会丢弃半角括号和句点；长文本里优先使用全角括号。译文 lint 会提示可能受影响的条目。未收录汉字显示为 `?`；未收录的拉丁扩展字母会尽量回退到 ASCII 字母。

## 故障排查

查看模组目录中的 `PrimordialisZH.log`。只有 Primordialis beta.7 的 AVX 与 SSE3 build 会启用字体桥接；其他 build 保持游戏原有文本路径。
