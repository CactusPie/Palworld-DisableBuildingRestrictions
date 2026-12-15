cmake_minimum_required(VERSION 3.24)

project(DisableBuildingRestrictions LANGUAGES C CXX)

include(FetchContent)

# Dear ImGui (overlay UI) and MinHook (DirectX hooks), pinned to release archives
# Only their sources are used: SOURCE_SUBDIR names a directory without a CMakeLists.txt, so their own
# build scripts are not run.
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
    URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-build)
FetchContent_Declare(minhook
    URL https://github.com/TsudaKageyu/minhook/archive/refs/tags/v1.3.4.tar.gz
    URL_HASH SHA256=1aebeae4ca898330c507860acc2fca2eb335fe446a3a2b8444c3bf8b2660a14e
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-build)
FetchContent_MakeAvailable(imgui minhook)

add_library(DisableBuildingRestrictions SHARED
    Exports.cpp
    Overlay.cpp
    Patches.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp
    ${minhook_SOURCE_DIR}/src/buffer.c
    ${minhook_SOURCE_DIR}/src/hook.c
    ${minhook_SOURCE_DIR}/src/trampoline.c
    ${minhook_SOURCE_DIR}/src/hde/hde64.c)

target_include_directories(DisableBuildingRestrictions PRIVATE
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${minhook_SOURCE_DIR}/include)

target_compile_features(DisableBuildingRestrictions PRIVATE cxx_std_17)

# Only the demo window is unused; disabling it keeps the DLL smaller
target_compile_definitions(DisableBuildingRestrictions PRIVATE IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS)

target_link_libraries(DisableBuildingRestrictions PRIVATE d3d11 d3d12 dxgi d3dcompiler delayimp)

# The DirectX DLLs are only loaded when the overlay starts, so the DLL also loads on a dedicated server
# without a graphics stack (e.g. Windows Server Core)
target_link_options(DisableBuildingRestrictions PRIVATE
    /DELAYLOAD:d3d11.dll /DELAYLOAD:d3d12.dll /DELAYLOAD:dxgi.dll /DELAYLOAD:d3dcompiler_47.dll)

# Static CRT, so the DLL has no runtime dependencies beyond Windows itself
set_property(TARGET DisableBuildingRestrictions PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")

set_source_files_properties(Exports.cpp Overlay.cpp Patches.cpp PROPERTIES COMPILE_OPTIONS "/W4;/permissive-")
