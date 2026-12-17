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

电台插件需要 VISE 加载。如果你已经在这份 VODKA 上用 VISE 成功加载过插件，只需下载下表的电台包，关闭游戏和启动器，直接看[第 3 步](#3-安装电台插件)。

### 1. 下载文件并找到 VODKA 根目录

| 发布页 | Windows x64 直接下载 |
| --- | --- |
| [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2) | [VISE-Runner-Bundle-0.6.2-windows-x64.zip](https://github.com/letilav0/VISE/releases/download/v0.6.2/VISE-Runner-Bundle-0.6.2-windows-x64.zip) |
| [VI Album Radio 0.1.3](https://github.com/BOYNEWBEE/VI-Album-Radio/releases/tag/v0.1.3) | [VI-Album-Radio-v0.1.3-windows-x64.zip](https://github.com/BOYNEWBEE/VI-Album-Radio/releases/download/v0.1.3/VI-Album-Radio-v0.1.3-windows-x64.zip) |

从发布页下载时，展开 **Assets**，按上表选择 ZIP。普通玩家无需下载 Developer SDK、Source code 或 Linux 包。`.sha256` 用于校验文件。电台包不含游戏、VODKA、VISE、歌曲和封面。

1. 保存进度，退出游戏并关闭 VODKA。
2. 在文件资源管理器中找到平时启动的 `vodka.exe`。**包含这个文件的文件夹就是 VODKA 根目录。** 如果从桌面启动，右键快捷方式，选择“打开文件所在的位置”。
3. 在 Windows 11 中，勾选“查看 → 显示 → 文件扩展名”，方便辨认 `.cmd`、`.asi` 和 `.txt`。已有其他加载器或同名 DLL 时，先备份相关文件。

### 2. 安装 VISE 前置

**VISE 压缩包可以解压到任意临时文件夹。安装器里的 Target folder 要选 VODKA 根目录。** 即使启动器里能看到 VISE 管理页，也请确认 VISE 已经安装。

1. 右键 VISE 的 ZIP，选择“全部解压”。可以直接用“下载”目录下的新文件夹，保留压缩包里的目录结构。
2. 打开解压后的文件夹，双击 `Install-VISE.cmd`。如果只看到一个同名文件夹，再打开一层。请勿直接在压缩包里运行脚本。
3. 在主菜单输入 `1`，按回车选择 **Install / Update VISE**。
4. 看到 **Target folder** 时，核对自动识别的路径，输入对应序号并回车。也可以输入 `B` 浏览，或粘贴包含 `vodka.exe` 的文件夹路径。选到能直接看见 `vodka.exe` 的这一层即可，别再进入 `plugins`。
5. 出现 **Trainer** 选项时，只装电台的玩家可选 **4 — None**。这会跳过修改器菜单，仍会安装 VISE 及其随包组件。
6. 看到 **VISE INSTALLED SUCCESSFULLY!** 后核对目标路径，按回车返回主菜单，输入 `0` 退出。打开 VODKA 根目录，确认 `xinput1_4.dll`、`vise_core.dll`、`vise.ini`、`profiles` 和 `plugins` 都与 `vodka.exe` 同级。

### 3. 安装电台插件

完整解压电台 ZIP，找到里面的 `plugins` 文件夹。根据你当前打开的位置，选一种复制方式即可。

| 你打开的目标位置 | 从解压目录复制什么 |
| --- | --- |
| VODKA 根目录，能看到 `vodka.exe` | 复制整个 `plugins` 文件夹，和已有文件夹合并。 |
| VODKA 下的 `plugins` 文件夹 | 打开解压包里的 `plugins`，只复制里面的 `VI-Album-Radio.asi` 和 `VI-Album-Radio` 文件夹。 |

确认 `plugins/VI-Album-Radio.asi` 和 `plugins/VI-Album-Radio/` 并排放在一起。请勿放到 `mods` 或 `plugins/plugins`。升级时替换旧的 `.asi`，保留自己的 `Albums` 和 `library.txt`。想保留原音量时，跳过覆盖 `volume.txt`。

### 4. 添加专辑和封面

打开 `plugins/VI-Album-Radio/Albums`。**初次安装时这里是空的。** 每张专辑新建一个文件夹，把歌曲和封面直接放在一起。下图用知更鸟的《空气蛹 INSIDE》《唯有追赶风的方向》和嘉音的《天琴座+》举例，只展示相关文件。

```text
VODKA/
├─ vodka.exe
├─ xinput1_4.dll
├─ vise_core.dll
├─ vise.ini
├─ profiles/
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

#### 使用外部音乐库（可选）

如果已经把专辑放进 `Albums`，可以跳过这一节。

1. 在 `plugins/VI-Album-Radio` 中复制 `library.example.txt`，把副本改名为 `library.txt`。
2. 第一行填写音乐库根目录的绝对路径，例如 `D:\Music`，不加引号，以 UTF-8 保存。打开这个目录时，应能直接看到各个专辑文件夹。
3. 重启游戏。配置生效后只扫描外部目录。要恢复默认的 `Albums`，移走 `library.txt` 并重启游戏。

### 5. 进游戏试听和调音量

1. 照常通过 VODKA 启动游戏。上车或步行时给角色戴上耳机，打开 **RADIO** 横栏。
2. 从最后一个原版电台继续向右切换，选中一张专辑试听。再切回原版电台或关台，确认本地音乐停止。暂不支持原生播放进度条。
3. 用记事本打开 `plugins/VI-Album-Radio/volume.txt`，把默认的 **35** 改成 0 到 100 的整数，例如 `25`，不加百分号。按 `Ctrl+S` 保存，约一秒后生效。0 静音，100 为原始输出。这个设置只影响自定义专辑，车内和耳机共用，独立于游戏的媒体音量滑块。

**改音量可以边听边调。增删歌曲或专辑、更换封面、修改音乐库路径后，需要重启游戏。**

## 排查问题

日志在运行后生成。每次排查时，请看最近一次启动的记录。

| 现象 | 检查方法 |
| --- | --- |
| 看不到新增电台 | 确认启动的是刚才安装的那份 VODKA。在 `vodka.exe` 旁的 `vise.log` 中搜索 `loaded plugin 'VI-Album-Radio.asi'`。若没有这行，先核对第 2、3 步的文件位置。 |
| 插件已加载，但扫描到 0 张专辑 | 打开 `plugins/VI-Album-Radio/logs/radio.log`，搜索 `music library` 和 `scan finished`。核对实际扫描路径、`library.txt` 和文件夹层级，确认专辑文件夹里至少有一首可播放的歌曲。 |
| 扫描到了专辑，横栏里却没有 | 在 `radio.log` 搜索 `wheel injection`，核对游戏版本。暂时停用其他修改同一电台栏的插件后重试。 |
| 有封面却没有声音 | 检查 `volume.txt` 是否为 0、系统输出设备和歌曲编码。`.ogg` 需采用 Vorbis 编码。查看 `radio.log` 中的 `audio: loading` 和音频错误记录。 |

反馈问题时，请附上游戏、VISE 和插件版本、复现步骤及相关日志片段。先隐去用户名、绝对路径和私人曲目名。

**停用或卸载**时先关闭游戏，再移走 `plugins/VI-Album-Radio.asi`。数据目录可能存有自己的音乐和配置，请保留。

## 开发与许可

[构建指南](docs/BUILD.md) 包含离线测试和生成发行压缩包的步骤。项目代码使用 [MIT 许可证](LICENSE)，依赖及参考项目见[第三方声明](THIRD_PARTY.md)。

这是独立制作的非官方 Mod，与 Rockstar Games 和 Take-Two Interactive 无隶属关系。
