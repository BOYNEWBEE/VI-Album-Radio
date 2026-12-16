# 构建与测试 / Build and test

[简体中文说明](../README.md) · [English overview](../README.en.md)

## Windows x64

已验证工具链为 MinGW-w64 GCC 15.2、Ninja 1.13、CMake 4.2 和 PowerShell 7。要求 CMake 3.24 或更新版本，支持 C++20 的 x64 编译器。请确保 `g++`、`cmake`、`ctest`、`cpack` 和 `ninja` 位于 PATH 中。

Use PowerShell 7 with the Windows x64 MinGW-w64 toolchain, CMake 3.24+ and Ninja on PATH. The repository includes the required SDK headers and decoder sources. No game installation, VISE runtime or network access is required for these tests.

```powershell
./scripts/release.ps1
```

脚本依次执行配置、编译、离线测试、ZIP 打包、文件清单检查和 SHA-256 校验。不会启动游戏或安装任何文件到运行器目录。

The verified ZIP and SHA-256 file are in `build/packages/`. The plugin alone is built at `build/plugins/VI-Album-Radio.asi`. The script does not launch the game or install into a runner.

## 分步执行 / Individual commands

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
cpack --config build/CPackConfig.cmake -B build/packages
```

## 验证范围 / Test coverage

- `viradio_tests` 覆盖扫描、封面、标签、解码、播放状态以及模拟电台列表。It uses small synthetic fixtures and a simulated station list.
- `viradio_host_smoke` 在模拟宿主加载实际 ASI。It checks startup, scanning and shutdown without a game. The missing game capability in its log is expected.
- `viradio_check_library` 是可选的本地检查工具。将测试专辑放入 `build/plugins/VI-Album-Radio/Albums`，或在上级数据目录写入 `library.txt`，再运行 `./build/viradio_check_library.exe`。它会静音解码并验证跳转，输出包含本地路径和歌曲信息。This optional tool reads your development library. Keep its output private.

## 游戏验证 / In-game verification

在匹配版本中测试空曲库、至少两张不同封面、原版与自定义台往返切换、关闭电台、上下车和重新启动。移走插件后应能正常使用所有原版电台。

For a release, verify the empty library, two distinct covers, switching back to stock stations, radio off, leaving the vehicle and restarting. Confirm that removing the ASI restores the original behavior.

## 发布 / Release

版本号取自根目录 CMakeLists.txt。更新版本时同步更新 README 和 CHANGELOG。GitHub Release 附件使用脚本验证过的 ZIP 与同名 .sha256 文件。个人配置、曲库和日志不得加入发行包。

The project version in CMakeLists.txt drives both the plugin and ZIP versions. Update the READMEs and changelog alongside it. Attach the verified ZIP and checksum to the GitHub release. Keep local configuration, music and logs private.
