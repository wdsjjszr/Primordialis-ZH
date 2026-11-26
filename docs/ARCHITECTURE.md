# 字体桥接工作方式

游戏的文本函数不能直接读取 UTF-8 汉字。本模组把 UTF-8 码点转换成游戏可绘制的两字节 token，再用临时字形表让游戏原来的测宽、换行和绘制代码继续工作。

## Token 与游戏字形表

`font_info.char_data` 指向 `draw_table[128]`。游戏把字节当作有符号数用于索引，因此高位字节会访问这 128 项之前的记录。

| `draw_table` 下标 | 输入字节 | 用途 |
|---:|---|---|
| 2–31 | `0x82`–`0x9F` | lead 字节；记录一组字形共用的 advance，供逐字节测宽 |
| 65–127 | `0xC1`–`0xFF` | trail 字节；advance 为 0 |
| 128–255 | `0x00`–`0x7F` | ASCII 字形；制表符 advance 为 0，用作软换行点 |
| 257–2175 | — | `row * 64 + trail` 对应的字形记录，供绘制时两字节解码 |

每个非 ASCII token 由 lead `0x80 + row` 和 trail `0xC0 + trail` 组成。相同 advance 的字形共享 lead 行，每行最多容纳 63 个字形；当前格式最多容纳 1,890 个非 ASCII 字符。遇到未收录字符时仅将该码点替换为 `?`，相邻已收录文字仍正常绘制。

UTF-8 汉字之间会插入零 advance 的软换行点；遇到中文行首禁则标点前或中文开括号后不插入换行点。

## 字体图集

四个字号共享一张 `8192×4096` 的 R8 纹理，像素数据每 texel 1 字节，占用 32 MiB。字号默认按 `1.10` 倍烘焙（可通过 `config/PrimordialisZH/font_scale.txt` 或 `fonts/font_scale.txt` 在 `0.50`–`2.00` 之间覆盖）；最小两档使用 2×2 过采样，其余字号使用 1×1。游戏固定的 UV 比例要求图集矩形偶数对齐，重排时同步扩大 quad 的边缘，保持 UV 与绘制尺寸一致。

图集字符集由标准版译文、可选详细版译文、键位名称汉化表、可选 `extra_chars.txt`（`config/PrimordialisZH/extra_chars.txt` 或 `translations/extra_chars.txt`，按剩余非 ASCII 容量安全截断）以及可打印 ASCII 组成。标准版的当前来源为游戏目录 `translations_zh_CN_new.tsv`；详细版译文暂缓更新，运行时如选择 `detailed` 会按 `英文 ← 标准版 ← 详细版` 叠层合并。可选 hook `get_keycode_name` 用于将游戏内硬编码的键位名称（用于控制设置页及提示占位符）本地化为中文，仅在字体桥接启用时生效。

## 配置与版本闸门

配置读取优先检查 profile 下的 `config/PrimordialisZH/`，避免 mod manager 更新时覆盖用户设置，未找到时回退到模组目录内对应路径（`translations/edition.txt`、`fonts/font_scale.txt`、`translations/extra_chars.txt`、`allow_unverified_build.txt`）。

默认版本闸门为 fail-closed，只对已验证的 beta.7 AVX/SSE3 build 及预期符号 RVA 安装 hooks。仅在显式开启实验开关（`allow_unverified_build.txt` 或环境变量 `PRIMORDIALIS_ZH_EXPERIMENTAL_BUILD=1`）时，允许未验证 build 尝试解析符号，并在上传纹理前调用原 `get_text_size` 做单字形测宽与 `\t` 软换行自检；自检不通过立即恢复原字体。游戏更新后可运行 `tools/verify_game_build.py` 批量核对新二进制的假设。

## 加载器 ABI 与兼容边界

构建产物使用 MinGW。Nucleus 由 MSVC 构建，因此模组只读取其开头两个函数指针（`ResolveSymbol`、`CreateHook`），不访问后续含 STL 容器的字段。当前 hook 直接调用 `CreateHook`，没有加入 Plasmid 的 hook chain；若其他模组也占用同一文本函数，加载顺序可能导致 hook 创建失败。要支持共享链，需要切换到 MSVC ABI 兼容的构建并通过 Plasmid 的 `P::Hook` 接口注册。

字体初始化重建期间，文本 hooks 使用共享锁读取桥接状态；初始化用独占锁保护游戏原字体重建、图集替换和字形表提交。任何失败都会重新调用游戏原字体初始化，再将文本路径留在原版状态。
