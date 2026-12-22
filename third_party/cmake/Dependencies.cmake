# 第三方依赖自动探测与链接配置（M3：libjpeg-turbo / zlib-ng / libpng / libwebp）
# 全部路径优先指向 D 盘与项目内 F 盘 third_party/prebuilt/，避免占用 C 盘

set(LIBJPEG_TURBO_ROOT "D:/libjpeg-turbo-gcc64" CACHE PATH "libjpeg-turbo 安装根目录")
set(JH_PREBUILT_PREFIX "${CMAKE_SOURCE_DIR}/third_party/prebuilt/mingw64" CACHE PATH "F 盘预编译静态库前缀")

# 1. 探测 libjpeg-turbo（使用静态目标 libjpeg-turbo::turbojpeg-static）
if(EXISTS "${LIBJPEG_TURBO_ROOT}/lib/cmake/libjpeg-turbo/libjpeg-turboConfig.cmake")
    set(libjpeg-turbo_DIR "${LIBJPEG_TURBO_ROOT}/lib/cmake/libjpeg-turbo")
    find_package(libjpeg-turbo CONFIG QUIET)
    if(TARGET libjpeg-turbo::turbojpeg-static)
        set(JH_ENABLE_JPEG ON CACHE BOOL "启用 libjpeg-turbo 编解码器" FORCE)
        message(STATUS "已接入 libjpeg-turbo（静态）: ${LIBJPEG_TURBO_ROOT}")
    endif()
else()
    message(STATUS "未在 ${LIBJPEG_TURBO_ROOT} 找到 libjpeg-turbo，跳过 JPEG 编解码器")
endif()

# 2. 探测 zlib-ng 与 libpng（来自 third_party/prebuilt/mingw64）
if(EXISTS "${JH_PREBUILT_PREFIX}/lib/libpng16.a" OR EXISTS "${JH_PREBUILT_PREFIX}/lib/libpng.a")
    set(JH_ZLIB_INCLUDE "${JH_PREBUILT_PREFIX}/include")
    find_library(JH_ZLIB_LIB NAMES zs z zlib zlibstatic PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH)
    find_library(JH_PNG_LIB NAMES png16 libpng16 png libpng PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH)
    if(JH_ZLIB_LIB AND JH_PNG_LIB)
        set(JH_ENABLE_PNG ON CACHE BOOL "启用 libpng + zlib-ng 编解码器" FORCE)
        message(STATUS "已接入 libpng（静态）: ${JH_PNG_LIB} + ${JH_ZLIB_LIB}")
    endif()
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libpng，跳过 PNG 编解码器（可运行 third_party/build_deps.ps1 构建）")
endif()

# 3. 探测 libwebp（来自 third_party/prebuilt/mingw64）
find_library(JH_WEBP_LIB NAMES webp libwebp PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH)
find_library(JH_SHARPYUV_LIB NAMES sharpyuv libsharpyuv PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH)
if(JH_WEBP_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/webp/encode.h")
    set(JH_ENABLE_WEBP ON CACHE BOOL "启用 libwebp 编解码器" FORCE)
    message(STATUS "已接入 libwebp（静态）: ${JH_WEBP_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libwebp，跳过 WebP 编解码器（可运行 third_party/build_deps.ps1 构建）")
endif()

# 封装辅助函数：将已启用的编解码器库与宏绑定到目标
function(jh_link_codec_dependencies target_name)
    if(JH_ENABLE_JPEG AND TARGET libjpeg-turbo::turbojpeg-static)
        target_link_libraries(${target_name} PRIVATE libjpeg-turbo::turbojpeg-static)
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_JPEG=1)
    endif()

    if(JH_ENABLE_PNG AND JH_PNG_LIB AND JH_ZLIB_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE "${JH_PNG_LIB}" "${JH_ZLIB_LIB}")
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_PNG=1)
    endif()

    if(JH_ENABLE_WEBP AND JH_WEBP_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        if(JH_SHARPYUV_LIB)
            target_link_libraries(${target_name} PRIVATE "${JH_WEBP_LIB}" "${JH_SHARPYUV_LIB}")
        else()
            target_link_libraries(${target_name} PRIVATE "${JH_WEBP_LIB}")
        endif()
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_WEBP=1)
    endif()
endfunction()
