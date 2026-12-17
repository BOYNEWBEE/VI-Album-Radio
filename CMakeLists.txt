cmake_minimum_required(VERSION 3.24)

project(VIAlbumRadio VERSION 0.1.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "VI Album Radio targets 64-bit Windows only")
endif()

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8)
endif()

option(VIRADIO_BUILD_TESTS "Build offline tests" ON)
option(VIRADIO_BUILD_PLUGIN "Build the VISE .asi plugin" ON)

# ---------------------------------------------------------------------------
# Portable core + platform + testable game logic
# ---------------------------------------------------------------------------
set_source_files_properties(third_party/stb/stb_vorbis.c PROPERTIES LANGUAGE CXX)
add_library(viradio_core STATIC
    third_party/stb/stb_vorbis.c
    src/core/text_util.cpp
    src/core/tag_reader.cpp
    src/core/cover.cpp
    src/core/scanner.cpp
    src/core/playback_state.cpp
    src/platform/audio_decoder.cpp
    src/platform/playback_engine.cpp
    src/platform/waveout_sink.cpp
    src/game/wheel_injector.cpp
    src/game/memory.cpp
    src/game/vise_bridge.cpp
)
target_include_directories(viradio_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vise/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dr_libs"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
)
target_compile_definitions(viradio_core PUBLIC
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)
if(WIN32)
    target_link_libraries(viradio_core PUBLIC winmm)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(viradio_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------------------
# VISE plugin (VI-Album-Radio.asi)
# ---------------------------------------------------------------------------
if(VIRADIO_BUILD_PLUGIN)
    add_library(VI-Album-Radio SHARED
        src/game/plugin.cpp
    )
    target_link_libraries(VI-Album-Radio PRIVATE viradio_core)
    target_compile_definitions(VI-Album-Radio PRIVATE VIRADIO_VERSION="${PROJECT_VERSION}")
    target_include_directories(VI-Album-Radio PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vise/include"
    )
    set_target_properties(VI-Album-Radio PROPERTIES
        PREFIX ""
        OUTPUT_NAME "VI-Album-Radio"
        SUFFIX ".asi"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/plugins"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/plugins"
    )
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # Keep the plugin self-contained: no libstdc++/libgcc/libwinpthread DLLs.
        target_link_options(VI-Album-Radio PRIVATE -static -static-libgcc -static-libstdc++ -s)
    endif()

    # Only ship explicitly named files. Never copy a player's library, config or logs.
    set(data_dir "plugins/VI-Album-Radio")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${data_dir}/Albums")
    install(FILES "$<TARGET_FILE:VI-Album-Radio>" DESTINATION plugins)
    install(DIRECTORY DESTINATION "${data_dir}/Albums")
    install(FILES packaging/README.txt packaging/library.example.txt packaging/volume.txt
                  LICENSE THIRD_PARTY.md DESTINATION "${data_dir}")
    foreach(dep IN ITEMS dr_libs stb vise)
        install(FILES "third_party/${dep}/LICENSE" DESTINATION "${data_dir}/licenses"
                RENAME "${dep}.txt")
    endforeach()
    set(CPACK_GENERATOR ZIP)
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
    set(CPACK_PACKAGE_FILE_NAME "VI-Album-Radio-v${PROJECT_VERSION}-windows-x64")
    set(CPACK_PACKAGE_CHECKSUM SHA256)
    include(CPack)
endif()

# ---------------------------------------------------------------------------
# Offline tests
# ---------------------------------------------------------------------------
if(VIRADIO_BUILD_TESTS)
    enable_testing()
    if(MINGW)
        add_link_options(-static)
    endif()
    add_executable(viradio_check_library tests/check_library.cpp)
    target_link_libraries(viradio_check_library PRIVATE viradio_core)
    target_compile_definitions(viradio_check_library PRIVATE VIRADIO_BUILD_DIR="${CMAKE_CURRENT_BINARY_DIR}")
    add_executable(viradio_tests
        tests/test_main.cpp
        tests/test_text.cpp
        tests/test_tags.cpp
        tests/test_cover.cpp
        tests/test_scan.cpp
        tests/test_playback.cpp
        tests/test_wheel.cpp
        tests/test_audio.cpp
    )
    target_link_libraries(viradio_tests PRIVATE viradio_core)
    target_include_directories(viradio_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
    )
    target_compile_definitions(viradio_tests PRIVATE
        VIRADIO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(viradio_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    add_test(NAME viradio_offline_tests COMMAND viradio_tests)
    set_tests_properties(viradio_offline_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        TIMEOUT 180
    )

    if(WIN32 AND VIRADIO_BUILD_PLUGIN)
        add_executable(viradio_host_smoke tests/test_host_smoke.cpp)
        target_include_directories(viradio_host_smoke PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vise/include"
        )
        target_compile_definitions(viradio_host_smoke PRIVATE
            VIRADIO_PLUGIN_PATH="$<TARGET_FILE:VI-Album-Radio>"
            VIRADIO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
            NOMINMAX
            WIN32_LEAN_AND_MEAN
        )
        add_dependencies(viradio_host_smoke VI-Album-Radio)
        add_test(NAME viradio_host_smoke COMMAND viradio_host_smoke)
        set_tests_properties(viradio_host_smoke PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            TIMEOUT 60
        )
    endif()
endif()
