VI Album Radio | Windows x64

中文
1. 关闭游戏。确认 VISE 已装在运行器旁。本版本适配游戏 1.0.2.1，测试环境为 VODKA 和 VISE 0.6.2。
2. 解压后把 plugins 目录合并到运行器目录。VI-Album-Radio.asi 应与本文件所在的 VI-Album-Radio 文件夹并列。
3. 在本文件旁的 Albums 目录下，每张专辑建一个子文件夹，放入自备的歌曲和封面。例如
   Albums\01_空气蛹 INSIDE\cover.jpg
   Albums\01_空气蛹 INSIDE\知更鸟 - 使一颗心免于哀伤.ogg
   Albums\02_天琴座+\cover.jpg
   Albums\02_天琴座+\嘉音 - 闪亮.ogg
   Albums\03_唯有追赶风的方向\cover.jpg
   Albums\03_唯有追赶风的方向\知更鸟 - 唯有追赶风的方向.ogg
4. 如需使用已有音乐库，复制 library.example.txt 为 library.txt，第一行改为音乐库根目录的绝对路径，保存为 UTF-8，不加引号。该目录取代 Albums。
5. 重启游戏，上车或给角色戴上耳机，使用原来的切台操作。曲库更改在下次启动时生效。
6. 打开本目录自带的 volume.txt，把默认值 35 改成 0 至 100 的整数。保存约一秒后生效。0 静音，100 恢复原始音量。升级时如需保留原音量，请跳过覆盖此文件。

支持 MP3、FLAC、WAV 和 Ogg Vorbis。优先读取 cover.jpg、cover.png、cover.jpeg，其次尝试同文件夹的其他 JPG 或 PNG。
排查问题时查看本目录的 logs\radio.log。停用时关闭游戏并移走 VI-Album-Radio.asi。保留自己的音乐和 library.txt。

English
1. Close the game. Install VISE beside the runner first. Tested with game build 1.0.2.1, VODKA and VISE 0.6.2.
2. Merge the extracted plugins folder into the runner directory. VI-Album-Radio.asi and the VI-Album-Radio folder belong side by side.
3. Create one folder per album under Albums beside this file. Supply your own tracks and a cover in each folder. See the example paths above.
4. Optional: copy library.example.txt to library.txt. Put the absolute path to your music root on the first line, in UTF-8 without quotes. It replaces Albums.
5. Restart the game and use the normal radio controls in a vehicle or on foot with headphones. Restart after changing the library.
6. Open the included volume.txt and change 35 to an integer from 0 (mute) to 100 (original level). Changes apply in about one second. Skip overwriting this file on upgrades to keep your setting.

Supported audio formats are MP3, FLAC, WAV and Ogg Vorbis. Prefer cover.jpg, cover.png or cover.jpeg. Other JPEG and PNG filenames also work.
For diagnostics see logs\radio.log in this folder. To disable, close the game and move VI-Album-Radio.asi out of plugins. Keep your music and library.txt.
