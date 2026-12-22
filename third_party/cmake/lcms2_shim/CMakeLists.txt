cmake_minimum_required(VERSION 3.16)
project(lcms2 LANGUAGES C)

# 使用源码目录（由 -DLCMS2_SRC_DIR 传入）
set(LCMS2_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../deps/lcms2" CACHE PATH "Little-CMS 源码目录")

file(GLOB LCMS2_SOURCES "${LCMS2_SRC_DIR}/src/*.c")

add_library(lcms2 STATIC ${LCMS2_SOURCES})
target_include_directories(lcms2
    PUBLIC
        $<BUILD_INTERFACE:${LCMS2_SRC_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${LCMS2_SRC_DIR}/src
)

install(TARGETS lcms2 ARCHIVE DESTINATION lib)
install(FILES
    "${LCMS2_SRC_DIR}/include/lcms2.h"
    "${LCMS2_SRC_DIR}/include/lcms2_plugin.h"
    DESTINATION include
)
