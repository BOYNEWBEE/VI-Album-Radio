// Offline host smoke test for the real VI-Album-Radio.asi.
//
// Loads the built plugin into a tiny process that implements just enough of
// the VISE host ABI to register a tick. There is no game, no VISE core and no
// Game UI bridge here, so the plugin must scan the Albums directory, notice
// the missing integration prerequisites, leave the (absent) stock radio alone
// and shut down cleanly. This proves the ASI exports/loads and its init/tick/
// shutdown paths do not crash outside the game.
#include <vise.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {

struct FakeHost {
    vise_tick_fn tick = nullptr;
    void* tick_user = nullptr;
    std::string logs;
};

void VISE_CALL fake_log(void* ctx, vise_log_level_t level, vise_str_view_t message)
{
    auto* host = static_cast<FakeHost*>(ctx);
    host->logs.append("[");
    host->logs += vise_status_name(static_cast<vise_status_t>(level)); // level marker only
    host->logs.append("] ");
    host->logs.append(message.data ? message.data : "", message.len);
    host->logs.push_back('\n');
}

vise_status_t VISE_CALL fake_register_tick(void* ctx, vise_tick_fn fn, void* user, vise_handle_t* out)
{
    auto* host = static_cast<FakeHost*>(ctx);
    host->tick = fn;
    host->tick_user = user;
    if (out)
        *out = {1u, 1u};
    return VISE_OK;
}

vise_status_t VISE_CALL fake_unregister_tick(void* ctx, vise_handle_t)
{
    auto* host = static_cast<FakeHost*>(ctx);
    host->tick = nullptr;
    host->tick_user = nullptr;
    return VISE_OK;
}

vise_status_t VISE_CALL fake_query_capability(void* ctx, vise_str_view_t name, int32_t* out_present)
{
    (void)ctx;
    if (out_present)
        *out_present = 0;
    const std::string n(name.data ? name.data : "", name.len);
    if (n == "script_tick" && out_present)
        *out_present = 1;
    return VISE_OK;
}

std::string fixture(const std::string& rel)
{
    return std::string(VIRADIO_SOURCE_DIR) + "/tests/fixtures/" + rel;
}

std::filesystem::path utf8_path(const std::string& text)
{
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
}

} // namespace

int main(int argc, char** argv)
{
    const bool external = argc == 3 && std::string(argv[1]) == "--library";
    const std::string expected_count = external ? argv[2] : "2";
    const auto plugin_path = utf8_path(VIRADIO_PLUGIN_PATH);
    std::printf("plugin: %s\n", VIRADIO_PLUGIN_PATH);

    HMODULE module = LoadLibraryExW(plugin_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!module) {
        std::printf("FAIL: LoadLibrary failed (%lu)\n", static_cast<unsigned long>(GetLastError()));
        return 1;
    }
    using InitFn = vise_status_t(VISE_CALL*)(const vise_host_api_v1*, vise_plugin_info_v1*);
    using ShutdownFn = void(VISE_CALL*)(const vise_host_api_v1*);
    const auto init = reinterpret_cast<InitFn>(reinterpret_cast<void*>(GetProcAddress(module, "vise_plugin_init")));
    const auto shutdown = reinterpret_cast<ShutdownFn>(reinterpret_cast<void*>(GetProcAddress(module, "vise_plugin_shutdown")));
    if (!init || !shutdown) {
        std::printf("FAIL: vise_plugin_init / vise_plugin_shutdown exports missing\n");
        return 1;
    }

    // Temporary data home with the two standard test albums.
    const auto home = std::filesystem::temp_directory_path() /
        (L"viradio_host_smoke_" + std::to_wstring(GetCurrentProcessId()));
    std::error_code ec;
    if (!std::filesystem::create_directory(home, ec))
        return 1;
    if (external) {
        const auto cfg = plugin_path.parent_path() / L"VI-Album-Radio" / L"library.txt";
        if (!std::filesystem::copy_file(cfg, home / L"library.txt", ec))
            return 1;
    } else for (const wchar_t* album : {L"01_夜航", L"02_晴天"}) {
        const std::filesystem::path src = utf8_path(fixture("albums")) / album;
        std::filesystem::create_directories(home / L"Albums" / album, ec);
        for (const auto& entry : std::filesystem::directory_iterator(src, ec))
            std::filesystem::copy_file(entry.path(), home / L"Albums" / album / entry.path().filename(),
                                       std::filesystem::copy_options::overwrite_existing, ec);
    }
    _wputenv_s(L"VI_ALBUM_RADIO_HOME", home.c_str());
    std::ofstream(home / L"volume.txt") << "26\n";

    FakeHost fake;
    vise_host_api_v1 host{};
    host.size = sizeof(host);
    host.abi_major = VISE_ABI_MAJOR;
    host.abi_minor = VISE_ABI_MINOR;
    host.ctx = &fake;
    host.log = &fake_log;
    host.register_tick = &fake_register_tick;
    host.unregister_tick = &fake_unregister_tick;
    host.query_capability = &fake_query_capability;

    vise_plugin_info_v1 info{};
    info.size = sizeof(info);
    const vise_status_t status = init(&host, &info);
    std::printf("init status: %s\n", vise_status_name(status));
    if (status != VISE_OK) {
        std::printf("FAIL: plugin init returned %s\n", vise_status_name(status));
        return 1;
    }
    if (!fake.tick) {
        std::printf("FAIL: plugin did not register a tick callback\n");
        return 1;
    }
    const std::string plugin_name(info.name.data ? info.name.data : "", info.name.len);
    std::printf("plugin: %s %.*s\n", plugin_name.c_str(), static_cast<int>(info.version.len),
                info.version.data ? info.version.data : "");

    std::ofstream(home / L"volume.txt") << "17\n";
    // Give the background scan time, then run a few ticks. Without a game the
    // plugin must stay idle (no crash, no wheel write).
    for (int i = 0; i < 100; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        if (i == 60)
            break;
    }
    for (int i = 0; i < 5; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        fake.tick(fake.tick_user, 0.016);
    }
    // Wait (bounded) for the scan thread to finish before shutdown.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for (int i = 0; i < 5; ++i)
        fake.tick(fake.tick_user, 0.016);
    shutdown(&host);
    if (fake.tick) {
        std::printf("FAIL: plugin did not unregister its tick\n");
        return 1;
    }

    std::ifstream log_file(home / L"logs" / L"radio.log");
    std::string log((std::istreambuf_iterator<char>(log_file)), std::istreambuf_iterator<char>());
    std::filesystem::remove_all(home, ec);

    const bool saw_scan = log.find("scan finished") != std::string::npos;
    const bool saw_albums = log.find("scan finished: " + expected_count + " album(s), 0 issue(s)") != std::string::npos;
    if (external)
        std::printf("%s\n", log.c_str());
    const bool saw_no_game = log.find("stock radio left untouched") != std::string::npos ||
                             log.find("cannot start game integration") != std::string::npos ||
                             log.find("radio manager") != std::string::npos;
    const bool saw_stop = log.find("VI Album Radio stopped") != std::string::npos;
    const bool volume_ok = log.find("local volume: 26%") != std::string::npos &&
                           log.find("local volume: 17%") != std::string::npos;
    std::printf("log checks: scan=%d albums=%d no_game=%d stopped=%d\n", saw_scan, saw_albums, saw_no_game, saw_stop);
    if (!(saw_scan && saw_albums && saw_no_game && saw_stop && volume_ok)) {
        std::printf("---- radio.log ----\n%s\n-------------------\n", log.c_str());
        std::printf("FAIL: host smoke test expectations not met\n");
        return 1;
    }
    std::printf("host smoke test passed\n");
    FreeLibrary(module);
    return 0;
}
