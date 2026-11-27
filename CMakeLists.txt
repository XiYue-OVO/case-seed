cmake_minimum_required(VERSION 3.20)

# CaseSeed - 本地 OI 样例（测试数据）生成器
# 仅使用 Windows SDK + C++17 标准库，无第三方依赖。
project(CaseSeed LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(CaseSeed WIN32
    src/main.cpp
    src/Common.cpp
    src/Config.cpp
    src/Expression.cpp
    src/Template.cpp
    src/RandomGen.cpp
    src/ProcessUtil.cpp
    src/FileDialogs.cpp
    src/Dialogs.cpp
    src/Worker.cpp
    src/D2DRender.cpp
    src/UIControls.cpp
    src/ModalDialog.cpp
    src/ZipWriter.cpp
    src/UpdateChecker.cpp
    src/AutoUpdate.cpp
    src/MainWindow.cpp
    src/resource.rc
)

# src 用于 C++ 头文件；项目根目录用于资源脚本查找 icon.ico
target_include_directories(CaseSeed PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

if(MSVC)
    target_compile_definitions(CaseSeed PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )
    # /utf-8 保证源码中的中文注释与字符串按 UTF-8 解释
    target_compile_options(CaseSeed PRIVATE /W4 /utf-8)
    # Release: /O2 + /MD，关闭调试符号；Debug 使用 /Od + /MDd
    target_compile_options(CaseSeed PRIVATE
        $<$<CONFIG:Debug>:/Od>
        $<$<NOT:$<CONFIG:Debug>>:/O2>
        $<$<CONFIG:Debug>:/MDd>
        $<$<NOT:$<CONFIG:Debug>>:/MD>
    )
    set_target_properties(CaseSeed PROPERTIES
        LINK_FLAGS "/SUBSYSTEM:WINDOWS"
    )
else()
    message(FATAL_ERROR "CaseSeed 仅支持 Visual Studio 2022 / MSVC 构建。")
endif()

# shell32/ole32 用于 IFileDialog；comctl32 用于通用控件视觉样式
target_link_libraries(CaseSeed PRIVATE
    shell32
    ole32
    oleaut32
    comctl32
    user32
    gdi32
    advapi32
    d2d1
    dwrite
    imm32
    winhttp
)
