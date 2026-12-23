cmake_minimum_required(VERSION 3.22)

project(JHImageConverter
    VERSION 0.4.0
    DESCRIPTION "高性能桌面端批量图片转换器"
    LANGUAGES CXX
)

# 强制使用 C++20 标准并关闭编译器扩展
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 默认生成编译数据库，便于 clangd 与编辑器索引
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 查找 Qt 6 必要组件（Quick / QuickControls2 / Svg / LinguistTools）
find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    QuickControls2
    Svg
    LinguistTools
)

# 启用 Qt 6 标准项目设置（自动处理 MOC/UIC/RCC 与 QML 策略）
qt_standard_project_setup(REQUIRES 6.5)

# 预留第三方库开关（后续阶段按需接入）
option(JH_ENABLE_JPEG "启用 libjpeg-turbo 编解码器" OFF)
option(JH_ENABLE_PNG "启用 libpng + zlib-ng 编解码器" OFF)
option(JH_ENABLE_WEBP "启用 libwebp 编解码器" OFF)
option(JH_ENABLE_AVIF "启用 libavif 编解码器" OFF)
option(JH_ENABLE_HEIC "启用 libheif 编解码器" OFF)
option(JH_ENABLE_JXL "启用 libjxl 编解码器" OFF)
option(JH_ENABLE_TIFF "启用 libtiff 编解码器" OFF)
option(JH_ENABLE_LCMS2 "启用 Little CMS 2 色彩管理" OFF)
option(JH_ENABLE_ZIMG "启用 zimg 高质量重采样" OFF)
option(JH_ENABLE_EXIV2 "启用 Exiv2 元数据处理" OFF)
option(JH_BUILD_TESTS "构建异步引擎自检测试" ON)

# 自动探测并配置第三方编解码依赖（D 盘 libjpeg-turbo 与 F 盘 third_party/prebuilt）
include(${CMAKE_CURRENT_SOURCE_DIR}/third_party/cmake/Dependencies.cmake)

# 头文件列表（与 src/ 目录镜像对应）
set(PROJECT_HEADERS
    include/core/Error.hpp
    include/core/Result.hpp
    include/core/Types.hpp
    include/core/ImageBuffer.hpp
    include/async/Task.hpp
    include/async/ThreadPool.hpp
    include/async/IoPool.hpp
    include/async/MemoryBudget.hpp
    include/codec/ICodec.hpp
    include/codec/CodecRegistry.hpp
    include/codec/BmpCodec.hpp
    include/pipeline/ColorManager.hpp
    include/pipeline/ConvertPipeline.hpp
    include/pipeline/FileScanner.hpp
    include/pipeline/ImageResizer.hpp
    include/pipeline/MetadataService.hpp
    include/pipeline/OutputReservation.hpp
    include/pipeline/SizeFitter.hpp
    include/models/TaskListModel.hpp
    include/models/ConversionSettings.hpp
    include/controllers/ConverterController.hpp
    include/controllers/LanguageManager.hpp
    include/controllers/SettingsStore.hpp
    include/providers/ThumbnailProvider.hpp
    include/utils/AndroidStorage.hpp
    include/utils/AtomicFile.hpp
    include/utils/CpuInfo.hpp
    include/utils/FormatUtils.hpp
    include/utils/MagicSniffer.hpp
)

# 源文件列表
set(PROJECT_SOURCES
    src/main.cpp
    src/core/ImageBuffer.cpp
    src/async/ThreadPool.cpp
    src/async/IoPool.cpp
    src/async/MemoryBudget.cpp
    src/codec/CodecRegistry.cpp
    src/codec/BmpCodec.cpp
    src/pipeline/ColorManager.cpp
    src/pipeline/ConvertPipeline.cpp
    src/pipeline/FileScanner.cpp
    src/pipeline/ImageResizer.cpp
    src/pipeline/MetadataService.cpp
    src/pipeline/OutputReservation.cpp
    src/pipeline/SizeFitter.cpp
    src/models/TaskListModel.cpp
    src/models/ConversionSettings.cpp
    src/controllers/ConverterController.cpp
    src/controllers/LanguageManager.cpp
    src/controllers/SettingsStore.cpp
    src/providers/ThumbnailProvider.cpp
    src/utils/AndroidStorage.cpp
    src/utils/AtomicFile.cpp
    src/utils/CpuInfo.cpp
    src/utils/FormatUtils.cpp
    src/utils/MagicSniffer.cpp
)

# 按开关条件加入已接入的第三方编解码器实现
set(CODEC_OPTIONAL_SOURCES)
if(JH_ENABLE_JPEG)
    list(APPEND PROJECT_HEADERS include/codec/JpegCodec.hpp)
    list(APPEND CODEC_OPTIONAL_SOURCES src/codec/JpegCodec.cpp)
endif()
if(JH_ENABLE_PNG)
    list(APPEND PROJECT_HEADERS include/codec/PngCodec.hpp)
    list(APPEND CODEC_OPTIONAL_SOURCES src/codec/PngCodec.cpp)
endif()
if(JH_ENABLE_WEBP)
    list(APPEND PROJECT_HEADERS include/codec/WebpCodec.hpp)
    list(APPEND CODEC_OPTIONAL_SOURCES src/codec/WebpCodec.cpp)
endif()
if(JH_ENABLE_TIFF)
    list(APPEND PROJECT_HEADERS include/codec/TiffCodec.hpp)
    list(APPEND CODEC_OPTIONAL_SOURCES src/codec/TiffCodec.cpp)
endif()
if(JH_ENABLE_AVIF)
    list(APPEND PROJECT_HEADERS include/codec/AvifCodec.hpp)
    list(APPEND CODEC_OPTIONAL_SOURCES src/codec/AvifCodec.cpp)
endif()
if(JH_ENABLE_HEIC)
    list(APPEND PROJECT_HEADERS include/codec/HeicCodec.hpp)
    list(APPEND CODEC_OPTIONAL_SOURCES src/codec/HeicCodec.cpp)
endif()
if(JH_ENABLE_JXL)
    list(APPEND PROJECT_HEADERS include/codec/JxlCodec.hpp)
    list(APPEND CODEC_OPTIONAL_SOURCES src/codec/JxlCodec.cpp)
endif()
list(APPEND PROJECT_SOURCES ${CODEC_OPTIONAL_SOURCES})

# QML 文件列表
set(PROJECT_QML_FILES
    qml/Main.qml
    qml/MobileMain.qml
    qml/theme/Theme.qml
    qml/components/TitleBar.qml
    qml/components/DropZone.qml
    qml/components/TaskItemDelegate.qml
    qml/components/SegmentedToggle.qml
    qml/components/StyledButton.qml
    qml/components/StyledSlider.qml
    qml/components/StyledSwitch.qml
    qml/components/StyledComboBox.qml
    qml/mobile/MobileTaskItem.qml
    qml/mobile/MobileOutputBar.qml
    qml/panels/LeftTaskPanel.qml
    qml/panels/RightSettingsPanel.qml
    qml/sections/FormatGrid.qml
    qml/sections/EncoderSection.qml
    qml/sections/ColorSection.qml
    qml/sections/TransformSection.qml
    qml/sections/ResizeSection.qml
    qml/sections/MetadataSection.qml
    qml/sections/OutputSection.qml
)

# 将 Theme.qml 注册为 QML 单例
set_source_files_properties(qml/theme/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

# Windows 下嵌入高清应用图标与版本信息资源
set(WIN32_APP_RESOURCE)
if(WIN32)
    set(WIN32_APP_RESOURCE resources/app_icon.rc)
endif()

# 创建主可执行程序
qt_add_executable(JHImageConverter
    ${PROJECT_HEADERS}
    ${PROJECT_SOURCES}
    ${WIN32_APP_RESOURCE}
)

# 隐藏 Release 模式控制台窗口；Debug 模式保留控制台便于查看中文日志
if(WIN32)
    set_target_properties(JHImageConverter PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()

# Android 打包配置：指定清单/Java 桥接目录、SDK 版本与应用名称
if(ANDROID)
    set_target_properties(JHImageConverter PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_TARGET_SDK_VERSION 36
        QT_ANDROID_COMPILE_SDK_VERSION 36
        QT_ANDROID_PACKAGE_NAME "com.jhstudio.imageconverter"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE 4
    )
    message(STATUS "已启用 Android 打包配置，ABI: ${CMAKE_ANDROID_ARCH_ABI}")
endif()

# 头文件包含路径
target_include_directories(JHImageConverter
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# 注册 QML 模块（URI: ImageConverter）
qt_add_qml_module(JHImageConverter
    URI ImageConverter
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    QML_FILES
        ${PROJECT_QML_FILES}
    RESOURCES
        resources/icons/app_icon.svg
)

# 编译多语言翻译资源（简体中文为源语言，编译繁体中文 / 英文 / 日文 .qm 并嵌入 :/i18n/）
set(PROJECT_TS_FILES
    resources/i18n/JHImageConverter_zh_TW.ts
    resources/i18n/JHImageConverter_en_US.ts
    resources/i18n/JHImageConverter_ja_JP.ts
)
qt_add_lrelease(JHImageConverter
    TS_FILES ${PROJECT_TS_FILES}
    QM_FILES_OUTPUT_VARIABLE JH_QM_FILES
)
foreach(qm_file IN LISTS JH_QM_FILES)
    get_filename_component(qm_name "${qm_file}" NAME)
    set_source_files_properties("${qm_file}" PROPERTIES QT_RESOURCE_ALIAS "${qm_name}")
endforeach()
qt_add_resources(JHImageConverter "translations"
    PREFIX "/i18n"
    FILES ${JH_QM_FILES}
)

# 链接 Qt 6 模块与已启用的第三方编解码库
target_link_libraries(JHImageConverter
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Svg
)
jh_link_codec_dependencies(JHImageConverter)

# 编译器选项配置（UTF-8 与高警告等级）
if(MSVC)
    target_compile_options(JHImageConverter PRIVATE
        /utf-8
        /W4
        /permissive-
    )
else()
    target_compile_options(JHImageConverter PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -finput-charset=UTF-8
        -fexec-charset=UTF-8
    )
    # Android NDK r27 (libc++ 18) 需启用 -fexperimental-library 以提供 std::jthread / std::stop_token
    if(ANDROID)
        target_compile_options(JHImageConverter PRIVATE -fexperimental-library)
        target_link_options(JHImageConverter PRIVATE -fexperimental-library)
    endif()
endif()

# 注入项目版本常量，供界面与日志使用
target_compile_definitions(JHImageConverter PRIVATE
    APP_NAME="JHImageConverter"
    APP_VERSION="${PROJECT_VERSION}"
)

# Windows 下预留 windeployqt 部署目标说明
if(WIN32)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${Qt6_DIR}/../../../bin")
    if(WINDEPLOYQT_EXECUTABLE)
        message(STATUS "已找到 windeployqt: ${WINDEPLOYQT_EXECUTABLE}")
    endif()
endif()

# 可选单元测试目标：验证 M2 异步引擎（协程、线程池、动态槽位、IO 原子写入、内存背压）
# Android 交叉编译模式下默认不构建桌面 CLI 单元测试
if(JH_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_executable(test_async_engine
        tests/test_async_engine.cpp
        src/async/ThreadPool.cpp
        src/async/IoPool.cpp
        src/async/MemoryBudget.cpp
        src/utils/AndroidStorage.cpp
        src/utils/CpuInfo.cpp
        src/utils/AtomicFile.cpp
    )
    target_include_directories(test_async_engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(test_async_engine PRIVATE Qt6::Core)
    if(MSVC)
        target_compile_options(test_async_engine PRIVATE /utf-8 /W4 /permissive-)
    else()
        target_compile_options(test_async_engine PRIVATE -Wall -Wextra -Wpedantic -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()
    add_test(NAME AsyncEngineTests COMMAND test_async_engine)

    # M3 编解码与端到端协程流水线测试（BMP / JPG / PNG / WebP 互转验证）
    add_executable(test_codecs
        tests/test_codecs.cpp
        src/core/ImageBuffer.cpp
        src/async/ThreadPool.cpp
        src/async/IoPool.cpp
        src/async/MemoryBudget.cpp
        src/codec/CodecRegistry.cpp
        src/codec/BmpCodec.cpp
        ${CODEC_OPTIONAL_SOURCES}
        src/pipeline/ColorManager.cpp
        src/pipeline/ConvertPipeline.cpp
        src/pipeline/ImageResizer.cpp
        src/pipeline/MetadataService.cpp
        src/pipeline/OutputReservation.cpp
        src/pipeline/SizeFitter.cpp
        src/utils/AndroidStorage.cpp
        src/utils/AtomicFile.cpp
        src/utils/CpuInfo.cpp
        src/utils/FormatUtils.cpp
        src/utils/MagicSniffer.cpp
    )
    target_include_directories(test_codecs PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(test_codecs PRIVATE Qt6::Core)
    jh_link_codec_dependencies(test_codecs)
    if(MSVC)
        target_compile_options(test_codecs PRIVATE /utf-8 /W4 /permissive-)
    else()
        target_compile_options(test_codecs PRIVATE -Wall -Wextra -Wpedantic -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()
    add_test(NAME CodecPipelineTests COMMAND test_codecs)

    # M4 高级处理与新格式测试（lcms2 色彩管理、Lanczos3 重采样、Exiv2 元数据与 TIFF 编解码）
    add_executable(test_m4_pipeline
        tests/test_m4_pipeline.cpp
        src/core/ImageBuffer.cpp
        src/async/ThreadPool.cpp
        src/async/IoPool.cpp
        src/async/MemoryBudget.cpp
        src/codec/CodecRegistry.cpp
        src/codec/BmpCodec.cpp
        ${CODEC_OPTIONAL_SOURCES}
        src/pipeline/ColorManager.cpp
        src/pipeline/ConvertPipeline.cpp
        src/pipeline/ImageResizer.cpp
        src/pipeline/MetadataService.cpp
        src/pipeline/OutputReservation.cpp
        src/pipeline/SizeFitter.cpp
        src/utils/AndroidStorage.cpp
        src/utils/AtomicFile.cpp
        src/utils/CpuInfo.cpp
        src/utils/FormatUtils.cpp
        src/utils/MagicSniffer.cpp
    )
    target_include_directories(test_m4_pipeline PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(test_m4_pipeline PRIVATE Qt6::Core)
    jh_link_codec_dependencies(test_m4_pipeline)
    if(MSVC)
        target_compile_options(test_m4_pipeline PRIVATE /utf-8 /W4 /permissive-)
    else()
        target_compile_options(test_m4_pipeline PRIVATE -Wall -Wextra -Wpedantic -finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()
    add_test(NAME M4AdvancedPipelineTests COMMAND test_m4_pipeline)
endif()
