# VI Album Radio

[English](README.en.md) · [构建与测试](docs/BUILD.md) · [更新记录](CHANGELOG.md)

把本地专辑加到 GTA VI 的 **RADIO 横栏**。每张专辑占一格，显示自己的封面。车内或步行戴耳机时，用原来的切台按键在游戏电台和本地专辑之间切换。

```text
原版电台  ⇄  空气蛹 INSIDE  ⇄  天琴座+  ⇄  唯有追赶风的方向
                  ↑
           使一颗心免于哀伤
                知更鸟
```

**适用环境**　Windows x64 · 游戏版本 1.0.2.1 · VODKA · [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2) · 离线单人游戏。其他版本尚未验证。

## 安装

1. 退出游戏。先按 [VISE 说明](https://github.com/letilav0/VISE#readme) 为运行器安装 VISE。确认 `vise_core.dll` 和 `vodka.exe` 位于同一目录。
2. 从本仓库 **Releases** 下载 `VI-Album-Radio-v0.1.3-windows-x64.zip`。GitHub 的 **Source code** 压缩包仅供编译。
3. 解压到运行器目录，合并 `plugins` 文件夹。保留已有插件和个人配置。确认 `plugins\VI-Album-Radio.asi` 存在，避免多套一层 `plugins` 或放到 `mods`。
4. 按下方示例放入音乐，再启动游戏。上车或给角色戴上耳机，打开 **RADIO**，从最后一个原版台继续向右切换。

## 调整本地音乐音量

打开安装包自带的 `plugins/VI-Album-Radio/volume.txt`，把默认值 **35** 改为 0 到 100 的整数，例如 `25`。保存后约一秒生效。0 静音，100 恢复 v0.1.2 的原始输出。只调整自定义专辑，耳机与车辆共用，暂不跟随游戏媒体音量滑块。升级时如需保留个人音量，请跳过覆盖此文件。

## 添加专辑

在资源管理器里，每张专辑建一个文件夹。下面用知更鸟的《空气蛹 INSIDE》《唯有追赶风的方向》和嘉音的《天琴座+》举例。文件名可以自行命名，歌曲和封面需自行提供。

```text
运行器目录/
├─ vodka.exe
├─ vise_core.dll
└─ plugins/
   ├─ VI-Album-Radio.asi
   └─ VI-Album-Radio/
      ├─ library.example.txt
      ├─ volume.txt
      └─ Albums/
         ├─ 01_空气蛹 INSIDE/
         │  ├─ cover.jpg
         │  ├─ 知更鸟 - 使一颗心免于哀伤.ogg
         │  ├─ 知更鸟 - 在银河中孤独摇摆.ogg
         │  ├─ 知更鸟 - 希望有羽毛和翅膀.ogg
         │  └─ 知更鸟 - 若我不曾见过太阳.ogg
         ├─ 02_天琴座+/
         │  ├─ cover.jpg
         │  ├─ 嘉音 - 丽都假日.ogg
         │  ├─ 嘉音 - 乐园游梦记.ogg
         │  ├─ 嘉音 - 十万次心跳.ogg
         │  ├─ 嘉音 - 原色.ogg
         │  ├─ 嘉音 - 原色 (1st Take Ver.).ogg
         │  └─ 嘉音 - 闪亮.ogg
         └─ 03_唯有追赶风的方向/
            ├─ cover.jpg
            └─ 知更鸟 - 唯有追赶风的方向.ogg
```

| 项目 | 读取规则 |
| --- | --- |
| 专辑 | 每个一级子文件夹对应一张专辑。按文件夹名称自然排序，显示时去掉 `01_` 之类的数字前缀。 |
| 曲目 | 支持 MP3、FLAC、WAV、Ogg Vorbis。只读取专辑目录直属文件。优先用曲目编号排序，缺失时按文件名自然排序。专辑内顺序循环。 |
| 封面 | 依次尝试 `cover.jpg`、`cover.png`、`cover.jpeg`，再按文件名尝试其他 JPEG 和 PNG。找不到可用图片时显示默认图。建议使用方形图片。 |
| 标签 | 读取歌曲标题和歌手。没有标题时使用去掉扩展名的文件名。 |
| 容量 | 启动时扫描排序后的前 16 个专辑文件夹，每张最多 512 首。没有可解码曲目的目录会跳过。 |

**已有音乐库**可以直接使用。把 `library.example.txt` 复制为同目录的 `library.txt`，在第一行填写音乐库根目录的绝对路径，例如 `D:\Music`，以 UTF-8 保存，不加引号。该目录下应当直接包含各个专辑文件夹。配置生效后只扫描这个目录。移走 `library.txt` 即可恢复默认的 `Albums`。

**增删专辑、更换封面或修改路径后请重启游戏。** 发行包不含歌曲、封面、游戏文件和 VISE 运行时。

## 排查问题

| 现象 | 先检查 |
| --- | --- |
| 看不到新增电台 | 在运行器目录的 `vise.log` 中搜索 `VI-Album-Radio.asi`，核对插件是否加载。 |
| 扫描到 0 张专辑 | 查看 `plugins/VI-Album-Radio/logs/radio.log` 最新一次启动后的 `music library` 和 `scanner` 记录。确认音乐直接放在根目录下的专辑子文件夹里。 |
| 扫描成功但没有新增位置 | 搜索 `wheel injection`，核对游戏版本。测试时暂时停用其他修改同一电台栏的插件。 |
| 有封面却没有声音 | 检查音频输出设备和曲目格式。`.ogg` 需要采用 Vorbis 编码。游戏的原生进度条尚未接入。 |

反馈问题时，请附上游戏、VISE 和插件版本、复现步骤及相关日志片段。先隐去用户名、绝对路径和私人曲目名。

**停用或卸载**时先关闭游戏，再移走 `plugins/VI-Album-Radio.asi`。数据目录可能存有自己的音乐和配置，请保留。

## 开发与许可

[构建指南](docs/BUILD.md) 包含离线测试和生成发行压缩包的步骤。项目代码使用 [MIT 许可证](LICENSE)，依赖及参考项目见[第三方声明](THIRD_PARTY.md)。

这是独立制作的非官方 Mod，与 Rockstar Games 和 Take-Two Interactive 无隶属关系。
