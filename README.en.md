# VI Album Radio

[简体中文](README.md) · [Build and test](docs/BUILD.md) · [Changelog](CHANGELOG.md)

Add local albums to the RADIO bar in GTA VI. Each album gets a separate tile with its own artwork. Use the usual station controls in vehicles or on foot with headphones.

**Tested setup** · Windows x64, game build 1.0.2.1, VODKA and [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2). Intended for offline single-player use. Other builds are unverified.

## Installation

VISE loads the radio plugin. If VISE already loads plugins in this copy of VODKA, download just the radio ZIP, close the game and launcher, and [skip to step 3](#3-install-the-radio-plugin).

### 1. Download the files and locate VODKA

| Release page | Direct download for Windows x64 |
| --- | --- |
| [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2) | [VISE-Runner-Bundle-0.6.2-windows-x64.zip](https://github.com/letilav0/VISE/releases/download/v0.6.2/VISE-Runner-Bundle-0.6.2-windows-x64.zip) |
| [VI Album Radio 0.1.3](https://github.com/BOYNEWBEE/VI-Album-Radio/releases/tag/v0.1.3) | [VI-Album-Radio-v0.1.3-windows-x64.zip](https://github.com/BOYNEWBEE/VI-Album-Radio/releases/download/v0.1.3/VI-Album-Radio-v0.1.3-windows-x64.zip) |

On each release page, expand **Assets** and choose the ZIP listed above. You can skip the Developer SDK, Source code archives and Linux builds. The `.sha256` file is a checksum. The radio ZIP does not include the game, VODKA, VISE, songs or artwork.

1. Save your game, quit and close VODKA.
2. In File Explorer, find the copy of `vodka.exe` you normally use. **The folder containing this file is the VODKA root folder.** If you use a desktop shortcut, right-click it and choose **Open file location**.
3. On Windows 11, enable **View → Show → File name extensions** to distinguish `.cmd`, `.asi` and `.txt` files. Back up any existing loader or DLLs with matching names.

### 2. Install VISE

**Extract the VISE ZIP to any temporary folder. Choose the VODKA root folder when the installer asks for the Target folder.** A VISE management page in the launcher alone does not confirm an installation.

1. Right-click the VISE ZIP and choose **Extract All**. A new folder under Downloads works fine. Keep the folder structure intact.
2. Open the extracted folder and double-click `Install-VISE.cmd`. If you see just one folder with the same name, open it first. Avoid running the script from inside the ZIP.
3. At the main menu, enter `1` and press Enter for **Install / Update VISE**.
4. At **Target folder**, check the detected paths. Enter the number beside the correct folder, type `B` to browse, or paste the folder path and press Enter. Choose the folder where you can see `vodka.exe`. Stop there, before opening `plugins`.
5. At the **Trainer** prompt, choose **4 — None** if you only want the radio. This skips the trainer menu and installs VISE and its bundled components.
6. When you see **VISE INSTALLED SUCCESSFULLY!**, verify the target path. Press Enter to return to the main menu and enter `0` to exit. In the VODKA root folder, look for `xinput1_4.dll`, `vise_core.dll`, `vise.ini`, `profiles` and `plugins` alongside `vodka.exe`.

### 3. Install the radio plugin

Extract the entire radio ZIP and locate its `plugins` folder. Pick one row based on the destination you have open in File Explorer.

| Destination | What to copy from the extracted ZIP |
| --- | --- |
| VODKA root folder, where you see `vodka.exe` | Copy the entire `plugins` folder and merge it with the existing folder. |
| The `plugins` folder inside VODKA | Open the extracted `plugins` folder. Copy just `VI-Album-Radio.asi` and the `VI-Album-Radio` folder. |

Check that `plugins/VI-Album-Radio.asi` and `plugins/VI-Album-Radio/` sit side by side. Avoid `mods` and `plugins/plugins`. When upgrading, replace the old `.asi` and keep your `Albums` and `library.txt`. Skip overwriting `volume.txt` to keep your volume setting.

### 4. Add music and artwork

Open `plugins/VI-Album-Radio/Albums`. **This folder is empty on a fresh install.** Create one folder per album and put the songs and cover directly inside it. The example below shows three albums by 知更鸟 and 嘉音. Unrelated files are omitted.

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

| Item | How the plugin reads it |
| --- | --- |
| Albums | Each direct subfolder is one album. Folder names sort in natural order. Optional numeric prefixes such as `01_` control the order and are hidden in the display name. |
| Tracks | MP3, FLAC, WAV and Ogg Vorbis are supported. Only files directly inside the album folder are read. Tracks sort by track number when available, otherwise by filename in natural order. Each album loops in sequence. |
| Artwork | The plugin tries `cover.jpg`, `cover.png` and `cover.jpeg` in that order, then other JPEG and PNG files in natural filename order. It uses a default image if needed. Square artwork works best. |
| Tags | The plugin reads title and artist tags. If the title is missing, it uses the filename without the extension. |
| Limits | At startup, the plugin scans the first 16 sorted folders, up to 512 tracks each. It skips folders with no playable tracks. |

#### Use an external music library (optional)

If you already put your albums in `Albums`, skip this section.

1. In `plugins/VI-Album-Radio`, make a copy of `library.example.txt` and name the copy `library.txt`.
2. On the first line, enter the absolute path to your music library, such as `D:\Music`. Save as UTF-8 without quotes. Opening this folder should show your album folders directly.
3. Restart the game. The plugin now scans only the external library. To return to `Albums`, remove `library.txt` and restart the game.

### 5. Test playback and adjust the volume

1. Launch the game through VODKA as usual. Get in a vehicle or put on headphones while on foot. Open the **RADIO** bar.
2. Scroll right past the last stock station and select an album. Switch back to a stock station or turn the radio off to check that local playback stops. The native progress bar is not integrated yet.
3. Open `plugins/VI-Album-Radio/volume.txt` in Notepad. Change the default **35** to a whole number from 0 to 100, such as `25`, without a percent sign. Press `Ctrl+S`. The change takes effect in about one second. Use 0 to mute or 100 for the original output level. This setting affects local albums in both vehicles and headphones, independently of the game's media volume slider.

**You can adjust the volume during playback. Restart the game after changing tracks, album folders, artwork or the library path.**

## Troubleshooting

Logs appear after launch. Check the most recent session in each file.

| Symptom | What to check |
| --- | --- |
| No new stations | Confirm you launched the copy of VODKA you installed the plugin into. Search `vise.log` beside `vodka.exe` for `loaded plugin 'VI-Album-Radio.asi'`. If the line is missing, check the file locations in steps 2 and 3. |
| Plugin loaded, but no albums found | Open `plugins/VI-Album-Radio/logs/radio.log` and search for `music library` and `scan finished`. Check the scan path, `library.txt` and folder structure. Each album folder needs at least one playable song. |
| Albums found, but no new tiles | Search `radio.log` for `wheel injection`. Check the game build and retry with other mods that change the radio bar temporarily disabled. |
| Artwork appears, but playback is silent | Check whether `volume.txt` is set to 0. Verify the output device and codec. Files with the `.ogg` extension must use Vorbis. Look for `audio: loading` and audio errors in `radio.log`. |

When reporting an issue, include the versions, reproduction steps and relevant log lines. Remove private paths, usernames and track names first.

To disable the mod, close the game and move `VI-Album-Radio.asi` out of `plugins`. Keep the data folder if it contains your music or settings.

## License

[MIT](LICENSE) · [Third-party notices and credits](THIRD_PARTY.md). Unofficial fan project, unaffiliated with Rockstar Games or Take-Two Interactive.
