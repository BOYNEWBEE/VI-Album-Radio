# VI Album Radio

[简体中文](README.md) · [Build and test](docs/BUILD.md) · [Changelog](CHANGELOG.md)

Add local albums to the RADIO bar in GTA VI. Each album gets a separate tile with its own artwork. Use the usual station controls in vehicles or on foot with headphones.

**Tested setup** · Windows x64, game build 1.0.2.1, VODKA and [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2). Intended for offline single-player use. Other builds are unverified.

## Installation

1. Close the game. Follow the [VISE instructions](https://github.com/letilav0/VISE#readme) to install VISE beside the runner.
2. Download `VI-Album-Radio-v0.1.3-windows-x64.zip` from **Releases**. The GitHub source archives require compilation.
3. Extract the archive beside `vodka.exe`, merging the `plugins` folder. Keep existing plugins and personal configuration. The ASI belongs directly in `plugins`.
4. Supply your own music and images as shown below. Launch the game, get in a car and scroll past the last stock station on the RADIO bar.

```text
plugins/
├── VI-Album-Radio.asi
└── VI-Album-Radio/
    ├── library.example.txt
    ├── volume.txt
    └── Albums/
        ├── 01_空气蛹 INSIDE/
        │   ├── cover.jpg
        │   ├── 知更鸟 - 使一颗心免于哀伤.ogg
        │   ├── 知更鸟 - 在银河中孤独摇摆.ogg
        │   ├── 知更鸟 - 希望有羽毛和翅膀.ogg
        │   └── 知更鸟 - 若我不曾见过太阳.ogg
        ├── 02_天琴座+/
        │   ├── cover.jpg
        │   ├── 嘉音 - 丽都假日.ogg
        │   ├── 嘉音 - 乐园游梦记.ogg
        │   ├── 嘉音 - 十万次心跳.ogg
        │   ├── 嘉音 - 原色.ogg
        │   ├── 嘉音 - 原色 (1st Take Ver.).ogg
        │   └── 嘉音 - 闪亮.ogg
        └── 03_唯有追赶风的方向/
            ├── cover.jpg
            └── 知更鸟 - 唯有追赶风的方向.ogg
```

## Local music volume

Open the included `plugins/VI-Album-Radio/volume.txt` and change **35** to a whole number from 0 (mute) to 100 (the original v0.1.2 level). Changes take effect in about one second. This setting applies to local albums in vehicles and headphones, independently of the game media slider. Skip overwriting this file on upgrades to keep your setting.

## Music library

- Each direct subfolder is one album. Numeric prefixes such as `01_` control the order and are hidden in the display name. The first 16 sorted folders are scanned, up to 512 tracks each. Empty or unplayable folders are skipped.
- MP3, FLAC, WAV and Ogg Vorbis are supported. Keep audio directly inside the album folder. Tracks loop in album order, sorted by track number and then by filename. Title and artist come from tags. Missing titles fall back to filenames.
- Images are tried in the order `cover.jpg`, `cover.png`, `cover.jpeg`, then other JPEG or PNG files in natural filename order. A default image is used when needed.
- To use another library, copy `library.example.txt` to `library.txt` beside it. Put the absolute path of the folder containing your album subfolders on the first line, for example `D:\Music`. Save as UTF-8 without quotes. This replaces the default library. Remove `library.txt` to return to `Albums`.

Restart the game after changing files. The native progress bar is not integrated yet. The archive contains the plugin and documentation only. Supply your own game, runner, VISE, artwork and music.

## Troubleshooting

Check `vise.log` beside the runner for the plugin name. In `plugins/VI-Album-Radio/logs/radio.log`, look for the most recent startup, library path, scan result and wheel registration. If a different radio mod is active, test with only one radio plugin. Check the output device and codec for silent tracks.

When reporting an issue, include the versions, reproduction steps and relevant log lines. Remove private paths, usernames and track names first.

To disable the mod, close the game and move `VI-Album-Radio.asi` out of `plugins`. Keep the data folder if it contains your music or settings.

## License

[MIT](LICENSE) · [Third-party notices and credits](THIRD_PARTY.md). Unofficial fan project, unaffiliated with Rockstar Games or Take-Two Interactive.
