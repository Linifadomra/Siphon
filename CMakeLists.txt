cmake_minimum_required(VERSION 3.16)
project(siphon VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# == Compiler warnings ==
if(MSVC)
    add_compile_options(/W3)
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# == Options ==
option(BUILD_SIPHON_CLI        "Build the siphon CLI executable"  OFF)
option(BUILD_SHARED_LIBS       "Build siphon as a shared library" OFF)
option(SIPHON_BUILD_TESTS      "Build siphon tests"               OFF)
option(SIPHON_FETCH_CONFLUENCE "Automatically fetch Confluence"   OFF)

# == Dependencies ==
set(CONFLUENCE_DOL_YAML OFF CACHE BOOL "" FORCE)

if(SIPHON_FETCH_CONFLUENCE)
    find_package(Confluence QUIET)
else()
    find_package(Confluence REQUIRED)
endif()

if(NOT TARGET confluence)
    include(FetchContent)
    FetchContent_Declare(
        confluence
        GIT_REPOSITORY https://github.com/Linifadomra/Confluence
        GIT_TAG        b2b77930801dfe3fad4b05f2744f0573f592b615
    )
    FetchContent_MakeAvailable(confluence)
endif()

find_package(ZLIB REQUIRED)
if(NOT (ZSTD_LIBRARIES AND ZSTD_INCLUDE_DIRS))
    find_package(PkgConfig)
    if(PkgConfig_FOUND)
        pkg_check_modules(ZSTD libzstd)
    endif()
endif()

if(NOT ZSTD_FOUND)
    find_library(ZSTD_LIBRARIES zstd)
    find_path(ZSTD_INCLUDE_DIRS zstd.h)
    if(ZSTD_LIBRARIES AND ZSTD_INCLUDE_DIRS)
        set(ZSTD_FOUND TRUE)
    endif()
endif()

# == Includes / Building ==

add_library(gc_util STATIC
    src/util/siphon_log.c
)
target_include_directories(gc_util PUBLIC src/util)

add_library(gc_disc STATIC
    src/disc/gc_disc.c
    src/disc/gc_disc_fst.c
    src/disc/gc_iso.c
    src/disc/gc_ciso.c
    src/disc/gc_gcz.c
    src/disc/gc_wia.c
    src/disc/gc_wbfs.c
    src/disc/gc_rvz.c
    src/disc/gc_wii.c
    src/disc/wiiu_disc.c
    src/disc/lzma.c
    src/encrypt/aes.c
    src/encrypt/platform.c
)

if(CMAKE_SIZEOF_VOID_P MATCHES "4")
    target_compile_definitions(gc_disc PRIVATE
            _FILE_OFFSET_BITS=64
    )
endif()

target_include_directories(gc_disc PUBLIC include PRIVATE src)
target_link_libraries(gc_disc PRIVATE ZLIB::ZLIB PUBLIC gc_util Confluence::confluence)

include(cmake/encrypt.cmake)
siphon_apply_crypto_backend(gc_disc)

if(ZSTD_FOUND)
    target_include_directories(gc_disc PRIVATE ${ZSTD_INCLUDE_DIRS})
    target_link_directories(gc_disc PUBLIC ${ZSTD_LIBRARY_DIRS})
    target_link_libraries(gc_disc PUBLIC ${ZSTD_LIBRARIES})
endif()

add_library(gc_dol STATIC
    src/dol/gc_symbols.c
    src/dol/gc_json.c
)
target_include_directories(gc_dol PUBLIC include src/dol)
target_link_libraries(gc_dol PUBLIC Confluence::confluence gc_disc)

set_target_properties(gc_util gc_disc PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

add_library(siphon src/siphon.c)
target_include_directories(siphon PUBLIC include)
target_link_libraries(siphon PUBLIC gc_dol)
set_target_properties(siphon PROPERTIES
    VERSION   ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR})

if(BUILD_SIPHON_CLI)
    add_executable(siphon-cli cmd/cli.c)
    target_link_libraries(siphon-cli PRIVATE siphon)
endif()

if(SIPHON_BUILD_TESTS)
    add_subdirectory(test)
endif()