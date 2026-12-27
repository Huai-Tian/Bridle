cmake_minimum_required(VERSION 3.20)
project(Bridle VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BRIDLE_BUILD_UI "Build the lightweight Win32 + WebView2 configurator (bridle-ui.exe)" ON)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(BRIDLE_ARCH "x64")
    set(BRIDLE_HOOK_TARGET "bridle_hook64")
    set(BRIDLE_MUSTANG_TARGET "bridle_mustang64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(BRIDLE_ARCH "x86")
    set(BRIDLE_HOOK_TARGET "bridle_hook32")
    set(BRIDLE_MUSTANG_TARGET "bridle_mustang32")
else()
    message(FATAL_ERROR "Unsupported pointer size: ${CMAKE_SIZEOF_VOID_P}")
endif()

# Microsoft Detours 4.0.1 static library (supports both x64 and x86)
add_library(detours STATIC
    third_party/detours/detours.cpp
    third_party/detours/disasm.cpp
    third_party/detours/modules.cpp
)
target_include_directories(detours PUBLIC third_party/detours)
target_compile_definitions(detours PRIVATE
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)
if(MSVC)
    set_property(TARGET detours PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(detours PRIVATE /W3)
endif()

# bridle_hook64.dll (x64) / bridle_hook32.dll (x86): pure filter + spawn propagation + incidental audit
add_library(${BRIDLE_HOOK_TARGET} SHARED
    src/hook/dllmain.cpp
    src/hook/hook_fs.cpp
    src/hook/hook_proc.cpp
    src/hook/hook_reg.cpp
    src/hook/hook_net.cpp
    src/hook/bridle_hook.def
    resources/bridle_hook.rc
)
target_include_directories(${BRIDLE_HOOK_TARGET} PRIVATE src)
target_compile_definitions(${BRIDLE_HOOK_TARGET} PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    BRIDLE_BUILDING_HOOK
)
target_link_libraries(${BRIDLE_HOOK_TARGET} PRIVATE detours ntdll advapi32 psapi)

# bridle_mustang64.exe / bridle_mustang32.exe: white-hat test horse for automated tests
add_executable(${BRIDLE_MUSTANG_TARGET}
    tests/mustang.cpp
)
target_compile_definitions(${BRIDLE_MUSTANG_TARGET} PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)
target_link_libraries(${BRIDLE_MUSTANG_TARGET} PRIVATE advapi32 psapi ws2_32 iphlpapi)

set(BRIDLE_TARGETS ${BRIDLE_HOOK_TARGET} ${BRIDLE_MUSTANG_TARGET})

# bridle.exe (x64): rule-driven CLI, IFEO reconciler, and dual-arch launcher/injector
if(BRIDLE_ARCH STREQUAL "x64")
    add_executable(bridle
        src/cli/main.cpp
        src/cli/rule_engine.cpp
        src/cli/ifeo.cpp
        resources/bridle.rc
    )
    target_include_directories(bridle PRIVATE src)
    target_compile_definitions(bridle PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )
    target_link_libraries(bridle PRIVATE advapi32 psapi shell32)
    list(APPEND BRIDLE_TARGETS bridle)

    if(MSVC)
        target_link_options(bridle PRIVATE
            /SUBSYSTEM:CONSOLE
            /MANIFEST:EMBED
            /MANIFESTUAC:NO
            "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/app.manifest"
        )
    endif()

    # bridlew.exe (x64): windowless launcher for IFEO / child-injection (zero console flash)
    add_executable(bridlew WIN32
        src/cli/main.cpp
        src/cli/rule_engine.cpp
        src/cli/ifeo.cpp
        resources/bridle.rc
    )
    target_include_directories(bridlew PRIVATE src)
    target_compile_definitions(bridlew PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        BRIDLE_WINDOWLESS
    )
    target_link_libraries(bridlew PRIVATE advapi32 psapi shell32)
    list(APPEND BRIDLE_TARGETS bridlew)

    if(MSVC)
        target_link_options(bridlew PRIVATE
            /SUBSYSTEM:WINDOWS
            /MANIFEST:EMBED
            /MANIFESTUAC:NO
            "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/app.manifest"
        )
    endif()

    if(BRIDLE_BUILD_UI)
        add_executable(bridle-ui WIN32
            src/ui/main.cpp
            src/ui/bridge.cpp
            resources/bridle_ui.rc
        )
        target_include_directories(bridle-ui PRIVATE src)
        target_compile_definitions(bridle-ui PRIVATE
            UNICODE
            _UNICODE
            WIN32_LEAN_AND_MEAN
            NOMINMAX
        )
        target_link_libraries(bridle-ui PRIVATE advapi32 dwmapi ole32 shell32 user32 uuid)
        list(APPEND BRIDLE_TARGETS bridle-ui)

        if(MSVC)
            target_link_options(bridle-ui PRIVATE
                /SUBSYSTEM:WINDOWS
                /MANIFEST:EMBED
                /MANIFESTUAC:NO
                "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/app.manifest"
            )
        endif()
    endif()
endif()

if(MSVC)
    foreach(t IN LISTS BRIDLE_TARGETS)
        set_property(TARGET ${t} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(${t} PRIVATE
            /W4
            /WX
            /utf-8
            /permissive-
            /EHsc
        )
    endforeach()
    target_link_options(${BRIDLE_MUSTANG_TARGET} PRIVATE /SUBSYSTEM:CONSOLE)
endif()
