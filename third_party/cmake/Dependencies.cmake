# 第三方依赖自动探测与链接配置（支持 Windows MinGW 与 Android NDK 双平台）
# 全部路径优先指向 D 盘与项目内 F 盘 third_party/prebuilt/，避免占用 C 盘

if(ANDROID)
    if(NOT CMAKE_ANDROID_ARCH_ABI)
        set(CMAKE_ANDROID_ARCH_ABI "arm64-v8a")
    endif()
    set(JH_PREBUILT_PREFIX "${CMAKE_SOURCE_DIR}/third_party/prebuilt/android-${CMAKE_ANDROID_ARCH_ABI}" CACHE PATH "Android 预编译静态库前缀")
    set(LIBJPEG_TURBO_ROOT "${JH_PREBUILT_PREFIX}" CACHE PATH "Android libjpeg-turbo 安装根目录")
    message(STATUS "Android 依赖探测目录: ${JH_PREBUILT_PREFIX}")
else()
    set(LIBJPEG_TURBO_ROOT "D:/libjpeg-turbo-gcc64" CACHE PATH "libjpeg-turbo 安装根目录")
    set(JH_PREBUILT_PREFIX "${CMAKE_SOURCE_DIR}/third_party/prebuilt/mingw64" CACHE PATH "F 盘预编译静态库前缀")
endif()

# 1. 探测 libjpeg-turbo（优先使用 CMake 静态目标，其次回退到直接探测 libturbojpeg.a）
if(EXISTS "${LIBJPEG_TURBO_ROOT}/lib/cmake/libjpeg-turbo/libjpeg-turboConfig.cmake")
    set(libjpeg-turbo_DIR "${LIBJPEG_TURBO_ROOT}/lib/cmake/libjpeg-turbo")
    find_package(libjpeg-turbo CONFIG QUIET)
    if(TARGET libjpeg-turbo::turbojpeg-static)
        set(JH_ENABLE_JPEG ON CACHE BOOL "启用 libjpeg-turbo 编解码器" FORCE)
        message(STATUS "已接入 libjpeg-turbo（静态）: ${LIBJPEG_TURBO_ROOT}")
    endif()
elseif(EXISTS "${JH_PREBUILT_PREFIX}/include/turbojpeg.h")
    find_library(JH_TURBOJPEG_LIB NAMES turbojpeg libturbojpeg PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    if(JH_TURBOJPEG_LIB)
        set(JH_ENABLE_JPEG ON CACHE BOOL "启用 libjpeg-turbo 编解码器" FORCE)
        message(STATUS "已接入 libjpeg-turbo（直接静态库）: ${JH_TURBOJPEG_LIB}")
    endif()
else()
    message(STATUS "未在 ${LIBJPEG_TURBO_ROOT} 找到 libjpeg-turbo，跳过 JPEG 编解码器")
endif()

# 2. 探测 zlib-ng 与 libpng（来自 third_party/prebuilt/mingw64）
find_library(JH_ZLIB_LIB NAMES zs z zlib zlibstatic PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_PNG_LIB NAMES png16 libpng16 png libpng PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_ZLIB_LIB AND JH_PNG_LIB)
    set(JH_ENABLE_PNG ON CACHE BOOL "启用 libpng + zlib-ng 编解码器" FORCE)
    message(STATUS "已接入 libpng（静态）: ${JH_PNG_LIB} + ${JH_ZLIB_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libpng，跳过 PNG 编解码器")
endif()

# 3. 探测 libwebp（含可选 libwebpmux / libwebpdemux 用于读写 ICC 配置文件）
find_library(JH_WEBP_LIB NAMES webp libwebp PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_WEBPMUX_LIB NAMES webpmux libwebpmux PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_WEBPDEMUX_LIB NAMES webpdemux libwebpdemux PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_SHARPYUV_LIB NAMES sharpyuv libsharpyuv PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_WEBP_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/webp/encode.h")
    set(JH_ENABLE_WEBP ON CACHE BOOL "启用 libwebp 编解码器" FORCE)
    message(STATUS "已接入 libwebp（静态）: ${JH_WEBP_LIB}")
    if(JH_WEBPMUX_LIB AND JH_WEBPDEMUX_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/webp/mux.h")
        set(JH_ENABLE_WEBPMUX ON CACHE BOOL "启用 libwebp ICC 元数据读写" FORCE)
        message(STATUS "已接入 libwebpmux / libwebpdemux（静态，支持 WebP ICC 读写）")
    endif()
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libwebp，跳过 WebP 编解码器")
endif()

# 4. 探测 libtiff
find_library(JH_TIFF_LIB NAMES tiff libtiff PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_TIFF_LIB AND JH_ZLIB_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/tiffio.h")
    set(JH_ENABLE_TIFF ON CACHE BOOL "启用 libtiff 编解码器" FORCE)
    message(STATUS "已接入 libtiff（静态）: ${JH_TIFF_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libtiff，跳过 TIFF 编解码器")
endif()

# 5. 探测 Little CMS 2 (lcms2)
find_library(JH_LCMS2_LIB NAMES lcms2 liblcms2 PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_LCMS2_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/lcms2.h")
    set(JH_ENABLE_LCMS2 ON CACHE BOOL "启用 Little CMS 2 色彩管理" FORCE)
    message(STATUS "已接入 lcms2（静态）: ${JH_LCMS2_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 lcms2，跳过 ICC 色彩管理")
endif()

# 6. 探测 Exiv2（含 xmpsdk 与 expat）
find_library(JH_EXIV2_LIB NAMES exiv2 libexiv2 PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_EXIV2_XMP_LIB NAMES exiv2-xmp libexiv2-xmp PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_EXPAT_LIB NAMES expat libexpat libexpatMD libexpatMT PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_EXIV2_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/exiv2/exiv2.hpp")
    set(JH_ENABLE_EXIV2 ON CACHE BOOL "启用 Exiv2 元数据处理" FORCE)
    message(STATUS "已接入 Exiv2（静态）: ${JH_EXIV2_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 Exiv2，跳过 EXIF/XMP 元数据迁移")
endif()

# 7. 探测 libavif + libaom
find_library(JH_AVIF_LIB NAMES avif libavif PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_AOM_LIB NAMES aom libaom PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_AVIF_LIB AND JH_AOM_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/avif/avif.h")
    set(JH_ENABLE_AVIF ON CACHE BOOL "启用 libavif 编解码器" FORCE)
    message(STATUS "已接入 libavif + libaom（静态）: ${JH_AVIF_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libavif/libaom，跳过 AVIF 编解码器")
endif()

# 8. 探测 libheif + libde265 + x265
find_library(JH_HEIF_LIB NAMES heif libheif PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_DE265_LIB NAMES de265 libde265 PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_X265_LIB NAMES x265 libx265 PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_HEIF_LIB AND JH_DE265_LIB AND JH_X265_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/libheif/heif.h")
    set(JH_ENABLE_HEIC ON CACHE BOOL "启用 libheif 编解码器" FORCE)
    message(STATUS "已接入 libheif + libde265 + x265（静态）: ${JH_HEIF_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libheif/libde265/x265，跳过 HEIC 编解码器")
endif()

# 9. 探测 libjxl（含 jxl_threads / jxl_cms / highway / brotli）
find_library(JH_JXL_LIB NAMES jxl libjxl PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_JXL_THREADS_LIB NAMES jxl_threads libjxl_threads PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_JXL_CMS_LIB NAMES jxl_cms libjxl_cms PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_HWY_LIB NAMES hwy libhwy PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_BROTLI_ENC_LIB NAMES brotlienc libbrotlienc PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_BROTLI_DEC_LIB NAMES brotlidec libbrotlidec PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(JH_BROTLI_COMMON_LIB NAMES brotlicommon libbrotlicommon PATHS "${JH_PREBUILT_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(JH_JXL_LIB AND JH_JXL_THREADS_LIB AND JH_JXL_CMS_LIB AND JH_HWY_LIB AND JH_BROTLI_ENC_LIB AND JH_BROTLI_DEC_LIB AND JH_BROTLI_COMMON_LIB AND EXISTS "${JH_PREBUILT_PREFIX}/include/jxl/encode.h")
    set(JH_ENABLE_JXL ON CACHE BOOL "启用 libjxl 编解码器" FORCE)
    message(STATUS "已接入 libjxl（静态）: ${JH_JXL_LIB}")
else()
    message(STATUS "未在 ${JH_PREBUILT_PREFIX} 找到 libjxl 完整静态库，跳过 JXL 编解码器")
endif()

# 封装辅助函数：将已启用的编解码器与图像处理库绑定到目标
function(jh_link_codec_dependencies target_name)
    if(JH_ENABLE_JPEG)
        if(TARGET libjpeg-turbo::turbojpeg-static)
            target_link_libraries(${target_name} PRIVATE libjpeg-turbo::turbojpeg-static)
            target_compile_definitions(${target_name} PRIVATE JH_ENABLE_JPEG=1)
        elseif(JH_TURBOJPEG_LIB)
            target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
            target_link_libraries(${target_name} PRIVATE "${JH_TURBOJPEG_LIB}")
            target_compile_definitions(${target_name} PRIVATE JH_ENABLE_JPEG=1)
        endif()
    endif()

    if(JH_ENABLE_PNG AND JH_PNG_LIB AND JH_ZLIB_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE "${JH_PNG_LIB}" "${JH_ZLIB_LIB}")
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_PNG=1)
    endif()

    if(JH_ENABLE_WEBP AND JH_WEBP_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        if(JH_ENABLE_WEBPMUX AND JH_WEBPMUX_LIB AND JH_WEBPDEMUX_LIB)
            target_link_libraries(${target_name} PRIVATE "${JH_WEBPMUX_LIB}" "${JH_WEBPDEMUX_LIB}")
            target_compile_definitions(${target_name} PRIVATE JH_ENABLE_WEBPMUX=1)
        endif()
        if(JH_SHARPYUV_LIB)
            target_link_libraries(${target_name} PRIVATE "${JH_WEBP_LIB}" "${JH_SHARPYUV_LIB}")
        else()
            target_link_libraries(${target_name} PRIVATE "${JH_WEBP_LIB}")
        endif()
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_WEBP=1)
    endif()

    if(JH_ENABLE_TIFF AND JH_TIFF_LIB AND JH_ZLIB_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE "${JH_TIFF_LIB}" "${JH_ZLIB_LIB}")
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_TIFF=1)
    endif()

    if(JH_ENABLE_LCMS2 AND JH_LCMS2_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE "${JH_LCMS2_LIB}")
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_LCMS2=1)
    endif()

    if(JH_ENABLE_EXIV2 AND JH_EXIV2_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE "${JH_EXIV2_LIB}")
        if(JH_EXIV2_XMP_LIB)
            target_link_libraries(${target_name} PRIVATE "${JH_EXIV2_XMP_LIB}")
        endif()
        if(JH_EXPAT_LIB)
            target_link_libraries(${target_name} PRIVATE "${JH_EXPAT_LIB}")
        endif()
        if(JH_ZLIB_LIB)
            target_link_libraries(${target_name} PRIVATE "${JH_ZLIB_LIB}")
        endif()
        if(WIN32)
            target_link_libraries(${target_name} PRIVATE ws2_32 psapi)
        endif()
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_EXIV2=1)
    endif()

    if(ANDROID)
        target_link_libraries(${target_name} PRIVATE log android)
    endif()

    if(JH_ENABLE_AVIF AND JH_AVIF_LIB AND JH_AOM_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE "${JH_AVIF_LIB}" "${JH_AOM_LIB}")
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_AVIF=1)
    endif()

    if(JH_ENABLE_HEIC AND JH_HEIF_LIB AND JH_DE265_LIB AND JH_X265_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE "${JH_HEIF_LIB}" "${JH_DE265_LIB}" "${JH_X265_LIB}")
        target_compile_definitions(${target_name} PRIVATE JH_ENABLE_HEIC=1 LIBHEIF_STATIC_BUILD=1)
    endif()

    if(JH_ENABLE_JXL AND JH_JXL_LIB AND JH_JXL_THREADS_LIB AND JH_JXL_CMS_LIB AND JH_HWY_LIB AND JH_BROTLI_ENC_LIB AND JH_BROTLI_DEC_LIB AND JH_BROTLI_COMMON_LIB)
        target_include_directories(${target_name} PRIVATE "${JH_PREBUILT_PREFIX}/include")
        target_link_libraries(${target_name} PRIVATE
            "${JH_JXL_LIB}"
            "${JH_JXL_THREADS_LIB}"
            "${JH_JXL_CMS_LIB}"
            "${JH_HWY_LIB}"
            "${JH_BROTLI_ENC_LIB}"
            "${JH_BROTLI_DEC_LIB}"
            "${JH_BROTLI_COMMON_LIB}"
        )
        target_compile_definitions(${target_name} PRIVATE
            JH_ENABLE_JXL=1
            JXL_STATIC_DEFINE=1
            JXL_THREADS_STATIC_DEFINE=1
            JXL_CMS_STATIC_DEFINE=1
        )
    endif()
endfunction()
