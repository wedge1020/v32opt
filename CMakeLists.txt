# ----------------------------------------------------------------------------
#   CMake build for v32opt, the Vircon32 assembly optimizer
#
#   Laid   out   after   the   Vircon32   DevTools'   own   CMake   setup
#   (ComputerSoftware/DevelopmentTools/CMakeLists.txt).   This    is   an
#   ALTERNATIVE  to the  base Makefile,  which keeps  working exactly  as
#   before; the two never share build products. Build out of tree:
#
#       mkdir build && cd build
#       cmake ..                 (MSYS2/MinGW: cmake -G "MSYS Makefiles" ..)
#       cmake --build .
#       cmake --install .        (may need sudo / an elevated shell)
#
#   Default install locations:
#       Linux / macOS: /usr/local/bin/v32opt
#                      /usr/local/share/man/man1/v32opt.1
#       Windows      : <Program Files>/Vircon32/v32tools/v32opt.exe
#                       with the README and manual page in
#                       v32tools/docs/v32opt
#   Change the root with -DCMAKE_INSTALL_PREFIX=<dir> (or
#   `cmake --install . --prefix <dir>`). -DDEST_LANG=es|fr installs the
#   Spanish or French manual page (and README) instead of the English one.
# ----------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.13...3.31)

# Refuse an  in-source build: CMake's generated  Makefile would overwrite
# the project's own hand-written base Makefile.
#
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "v32opt: in-source CMake builds are not supported -- they would "
        "overwrite the base Makefile. Build in a separate directory:\n"
        "    mkdir build && cd build && cmake ..\n"
        "First remove the CMakeCache.txt and CMakeFiles/ just created here.")
endif()

# By default, project configuration will be Release
# (must be done before project() statement)
#
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING
        "Choose the type of build (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
endif()

# ----------------------------------------------------------------------------
#   VERSION (single source: inc/v32opt.h)
# ----------------------------------------------------------------------------

# The  full  version string,  e.g.  "20261009-dev",  read from  the  same
# #define that `v32opt  --version` prints and `make  version` stamps into
# the man page. Re-run configuration automatically when it changes.
#
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/inc/v32opt.h" V32OPT_VERSION_LINE
     REGEX "^#define[ \t]+VERSION[ \t]+\"[^\"]*\"")
string(REGEX REPLACE "^#define[ \t]+VERSION[ \t]+\"([^\"]*)\".*" "\\1"
       V32OPT_VERSION "${V32OPT_VERSION_LINE}")
if(NOT V32OPT_VERSION)
    message(FATAL_ERROR "v32opt: could not read VERSION from inc/v32opt.h")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/inc/v32opt.h")

# project()  only takes  a numeric  version: derive  YYYY.MM.DD from  the
# leading date (the "-dev"/"-release" status is kept in V32OPT_VERSION).
#
if(V32OPT_VERSION MATCHES "^([0-9][0-9][0-9][0-9])([0-9][0-9])([0-9][0-9])")
    set(V32OPT_NUMERIC_VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")
else()
    set(V32OPT_NUMERIC_VERSION "0.0.0")
endif()

# ----------------------------------------------------------------------------
#   DEFINE THE PROJECT
# ----------------------------------------------------------------------------

project(v32opt
        VERSION ${V32OPT_NUMERIC_VERSION}
        DESCRIPTION "Assembly optimizer for the Vircon32 fantasy console"
        HOMEPAGE_URL "https://github.com/wedge1020/v32opt"
        LANGUAGES C)

# ----------------------------------------------------------------------------
#   IDENTIFY HOST ENVIRONMENT
# ----------------------------------------------------------------------------

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(TARGET_BITS "64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(TARGET_BITS "32")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(TARGET_OS "windows")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(TARGET_OS "mac")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(TARGET_OS "linux")
else()
    set(TARGET_OS "${CMAKE_SYSTEM_NAME}")
endif()

# v32opt uses  getopt_long() and strcasecmp(), which  MinGW, glibc, musl,
# macOS and  the BSDs all provide  but Visual C++ does  not. The Vircon32
# DevTools are likewise built with MSYS2 + MinGW on Windows.
#
include(CheckIncludeFile)
check_include_file(getopt.h V32OPT_HAVE_GETOPT_H)
if(NOT V32OPT_HAVE_GETOPT_H)
    message(FATAL_ERROR
        "v32opt: <getopt.h> not found. v32opt needs a POSIX-style C "
        "library (getopt_long, strcasecmp). On Windows, build with "
        "MSYS2, from a UCRT64 shell (CLANGARM64 on Windows on Arm):\n"
        "    cmake -G \"MSYS Makefiles\" ..")
endif()

# ----------------------------------------------------------------------------
#   INSTALL LOCATIONS
# ----------------------------------------------------------------------------

# On Windows,  CMake's default prefix would  be "<Program Files>/v32opt".
# Install into the Vircon32 tree instead ("<Program Files>/Vircon32", the
# DevTools' own  default root), under  v32tools/ -- the folder  the other
# community tools  (v32lua, v32c++) share, next  to the official DevTools/.
# An explicit  -DCMAKE_INSTALL_PREFIX always wins. (Only when the default
# has the  usual "<Program  Files>/v32opt" shape  -- the  parent is  then
# whichever of "Program Files" or  "Program Files (x86)" CMake picked for
# this toolchain, exactly as for the DevTools.)
#
if(TARGET_OS STREQUAL "windows" AND CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    get_filename_component(V32OPT_PREFIX_NAME   "${CMAKE_INSTALL_PREFIX}" NAME)
    get_filename_component(V32OPT_PROGRAM_FILES "${CMAKE_INSTALL_PREFIX}" DIRECTORY)
    if(V32OPT_PREFIX_NAME STREQUAL PROJECT_NAME)
        set(CMAKE_INSTALL_PREFIX "${V32OPT_PROGRAM_FILES}/Vircon32" CACHE PATH
            "Install path prefix, prepended onto install directories." FORCE)
    endif()
endif()

include(GNUInstallDirs)   # bin, share/man (CMAKE_INSTALL_PREFIX defaults to /usr/local on Unix)

if(TARGET_OS STREQUAL "windows")
    set(V32OPT_DEFAULT_BINDIR "v32tools")
    set(V32OPT_DEFAULT_MANDIR "v32tools/docs/v32opt")
    set(V32OPT_DEFAULT_DOCDIR "v32tools/docs/v32opt")
else()
    set(V32OPT_DEFAULT_BINDIR "${CMAKE_INSTALL_BINDIR}")
    set(V32OPT_DEFAULT_MANDIR "${CMAKE_INSTALL_MANDIR}/man1")
    set(V32OPT_DEFAULT_DOCDIR "")   # Unix: the man page is the documentation
endif()

set(V32OPT_INSTALL_BINDIR "${V32OPT_DEFAULT_BINDIR}" CACHE STRING
    "Where the v32opt executable is installed (relative to CMAKE_INSTALL_PREFIX)")
set(V32OPT_INSTALL_MANDIR "${V32OPT_DEFAULT_MANDIR}" CACHE STRING
    "Where the v32opt.1 manual page is installed (relative to CMAKE_INSTALL_PREFIX)")
set(V32OPT_INSTALL_DOCDIR "${V32OPT_DEFAULT_DOCDIR}" CACHE STRING
    "Where README.md is installed (relative to CMAKE_INSTALL_PREFIX; empty = not installed)")

# Language of the installed documentation: en (default), es or fr. The
# translated files (man/v32opt.es.1, README.es.md, ...) are installed
# under the plain names (v32opt.1, README.md), so `man v32opt` shows the
# chosen language. Same setting as the base Makefile's DEST_LANG=; a
# DEST_LANG environment variable at first configure is honored too.
#
if(DEFINED ENV{DEST_LANG} AND NOT "$ENV{DEST_LANG}" STREQUAL "")
    set(V32OPT_DEFAULT_LANG "$ENV{DEST_LANG}")
else()
    set(V32OPT_DEFAULT_LANG "en")
endif()
set(DEST_LANG "${V32OPT_DEFAULT_LANG}" CACHE STRING
    "Language of the installed manual page and README: en, es or fr")
set_property(CACHE DEST_LANG PROPERTY STRINGS en es fr)
if(DEST_LANG STREQUAL "")
    set(DEST_LANG "en" CACHE STRING
        "Language of the installed manual page and README: en, es or fr" FORCE)
endif()
if(NOT DEST_LANG MATCHES "^(en|es|fr)$")
    message(FATAL_ERROR "v32opt: DEST_LANG must be en, es or fr (got '${DEST_LANG}')")
endif()
if(DEST_LANG STREQUAL "en")
    set(V32OPT_MAN_SOURCE    "man/v32opt.1")
    set(V32OPT_README_SOURCE "README.md")
else()
    set(V32OPT_MAN_SOURCE    "man/v32opt.${DEST_LANG}.1")
    set(V32OPT_README_SOURCE "README.${DEST_LANG}.md")
endif()

# ----------------------------------------------------------------------------
#   SOURCE FILES
# ----------------------------------------------------------------------------

# Same set the base Makefile  builds (src/Makefile's CORE_SRCS plus every
# src/peephole/*.c). CONFIGURE_DEPENDS re-globs when a pass is added.
#
set(V32OPT_CORE_SRC
    src/main.c
    src/args.c
    src/tools.c
    src/cfg.c
    src/stack.c
    src/dce.c
    src/cse.c
    src/inline.c
    src/promote.c
    src/helpers.c
    src/defines.c
    src/liveness.c
    src/loops.c
    src/profile.c
    src/hints.c
    src/srcmarks.c
    src/layout.c)

file(GLOB V32OPT_PEEPHOLE_SRC CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/src/peephole/*.c")

file(GLOB V32OPT_HEADERS "${CMAKE_CURRENT_SOURCE_DIR}/inc/*.h")

# ----------------------------------------------------------------------------
#   EXECUTABLE
# ----------------------------------------------------------------------------

add_executable(v32opt ${V32OPT_CORE_SRC} ${V32OPT_PEEPHOLE_SRC} ${V32OPT_HEADERS})

target_include_directories(v32opt PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/inc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")

# C99  with  the  platform's extensions  (gnu99):  strcasecmp/strdup  are
# declared by the system headers in that mode.
#
set_target_properties(v32opt PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS ON)

# Warning flags, matching src/Makefile where the compiler supports them
#
include(CheckCCompilerFlag)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(v32opt PRIVATE -Wall -Wextra)
    check_c_compiler_flag(-Wno-format-truncation V32OPT_HAVE_WNO_FORMAT_TRUNCATION)
    if(V32OPT_HAVE_WNO_FORMAT_TRUNCATION)
        target_compile_options(v32opt PRIVATE -Wno-format-truncation)
    endif()
endif()

# libm, where it is a separate library (src/Makefile links -lm too)
#
if(UNIX AND NOT APPLE)
    target_link_libraries(v32opt PRIVATE m)
endif()

# MinGW:  link  the  C  runtime  support  statically,  so  the  installed
# v32opt.exe needs no MinGW DLLs next to it.
#
option(V32OPT_STATIC_MINGW "Statically link MinGW runtime libraries" ON)
if(MINGW AND V32OPT_STATIC_MINGW)
    target_link_options(v32opt PRIVATE -static)
endif()

# ----------------------------------------------------------------------------
#   SHOW BUILD INFORMATION IN PRETTY FORMAT
# ----------------------------------------------------------------------------

message(STATUS "******** v32opt ********")
message(STATUS "Version: ${V32OPT_VERSION}")
if(NOT TARGET_OS STREQUAL "mac")
    message(STATUS "Target OS: ${TARGET_OS} ${TARGET_BITS}bit")
else()
    message(STATUS "Target OS: ${TARGET_OS} ${TARGET_BITS}bit (SDK: ${CMAKE_OSX_SYSROOT})")
endif()
message(STATUS "Compiler: ${CMAKE_C_COMPILER}")
if(CMAKE_CONFIGURATION_TYPES)
    message(STATUS "Build type: (chosen at build time)")
else()
    message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
endif()
message(STATUS "Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS " * executable  -> ${V32OPT_INSTALL_BINDIR}")
message(STATUS " * scripts     -> ${V32OPT_INSTALL_BINDIR} (v32prof.py, v32srcmark.py)")
message(STATUS " * manual page -> ${V32OPT_INSTALL_MANDIR} (language: ${DEST_LANG})")
if(V32OPT_INSTALL_DOCDIR)
    message(STATUS " * README      -> ${V32OPT_INSTALL_DOCDIR}")
endif()

# ----------------------------------------------------------------------------
#   DEFINE THE INSTALL PROCESS
# ----------------------------------------------------------------------------

# On Windows the DLLs v32opt.exe loads from the toolchain are installed
# beside it (none while V32OPT_STATIC_MINGW links it -static, as it does by
# default): cmake/V32WindowsRuntime.cmake. CMake does not do this when
# cross-compiling (from Linux, say).
if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/V32WindowsRuntime.cmake")
    install(TARGETS v32opt
            RUNTIME_DEPENDENCIES ${V32_WINDOWS_RUNTIME_OPTIONS}
            RUNTIME DESTINATION "${V32OPT_INSTALL_BINDIR}"
            COMPONENT binaries)
else()
    install(TARGETS v32opt
            RUNTIME DESTINATION "${V32OPT_INSTALL_BINDIR}"
            COMPONENT binaries)
endif()

# The helper scripts (Python 3): v32prof.py (line profiles for --profile)
# and v32srcmark.py (source markers for the stock compiler's output).
install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/v32prof.py"
                 "${CMAKE_CURRENT_SOURCE_DIR}/scripts/v32srcmark.py"
        DESTINATION "${V32OPT_INSTALL_BINDIR}"
        COMPONENT binaries)

install(FILES "${V32OPT_MAN_SOURCE}"
        DESTINATION "${V32OPT_INSTALL_MANDIR}"
        RENAME v32opt.1
        COMPONENT documentation)

if(V32OPT_INSTALL_DOCDIR)
    install(FILES "${V32OPT_README_SOURCE}"
            DESTINATION "${V32OPT_INSTALL_DOCDIR}"
            RENAME README.md
            COMPONENT documentation)
endif()

# `cmake  --build  .  --target   uninstall`  removes  whatever  the  last
# install  put  down  (CMake  has no  built-in  uninstall;  this  replays
# install_manifest.txt).
#
if(NOT TARGET uninstall)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cmake_uninstall.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        @ONLY)
    add_custom_target(uninstall
        COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        COMMENT "Uninstalling v32opt")
endif()

# ----------------------------------------------------------------------------
#   SMOKE TESTS (ctest)
# ----------------------------------------------------------------------------

# Light  checks that  need  no  Vircon32 tools:  the  binary reports  the
# expected version, every unit-test input under testing/ optimizes at
# -O3 in  both language modes without  error, and  the long-lines and
# promote checks (testing/long-lines/run.sh, testing/promote/run.sh)
# pass. The full unit  suite (which assembles and packs both versions
# with the Vircon32 DevTools) is still `make tests` in the base Makefile.
#
option(BUILD_TESTING "Define the ctest smoke tests" ON)
if(BUILD_TESTING)
    enable_testing()
    add_test(NAME version COMMAND v32opt --version)
    set_tests_properties(version PROPERTIES
        PASS_REGULAR_EXPRESSION "${V32OPT_VERSION}")

    file(GLOB V32OPT_TEST_INPUTS "${CMAKE_CURRENT_SOURCE_DIR}/testing/*/*.asm")
    foreach(input ${V32OPT_TEST_INPUTS})
        get_filename_component(unit "${input}" NAME_WE)
        if(unit MATCHES "Opt$")
            continue()
        endif()
        # The same file name can appear in two testing/ subdirectories
        # (known_peephole_movs.asm does), so the directory is part of the name.
        get_filename_component(dir "${input}" DIRECTORY)
        get_filename_component(dir "${dir}" NAME)
        foreach(mode c lua)
            add_test(NAME "O3-${mode}-${dir}-${unit}"
                     COMMAND v32opt "${input}" -O3 -L ${mode}
                             -o "${CMAKE_CURRENT_BINARY_DIR}/testing/${dir}-${unit}.${mode}.asm")
        endforeach()
    endforeach()
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/testing")

    # Assembly lines of any length (needs bash, and no Vircon32 tools).
    find_program(V32OPT_BASH bash)
    if(V32OPT_BASH)
        add_test(NAME long-lines
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/long-lines/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # Missing output folders are created (-o, --dot); a file in the way still fails.
        add_test(NAME output-folders
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/output-folders/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # The promote passes' safety checks (testing/promote/promote.asm).
        add_test(NAME promote
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/promote/run.sh"
                         "$<TARGET_FILE:v32opt>")
        add_test(NAME data-trailing
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/data-trailing/run.sh"
                         "$<TARGET_FILE:v32opt>")
        add_test(NAME constant-address
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/constant-address/run.sh"
                         "$<TARGET_FILE:v32opt>")
        add_test(NAME peephole-abs
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/peephole-abs/run.sh"
                         "$<TARGET_FILE:v32opt>")
        add_test(NAME loop-hoist
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/loop-hoist/run.sh"
                         "$<TARGET_FILE:v32opt>")
        add_test(NAME loop-scope
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/loop-scope/run.sh"
                         "$<TARGET_FILE:v32opt>")
        add_test(NAME lea-dead
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/lea-dead/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # --trigger-max=0: no pass changes anything.
        add_test(NAME trigger-max
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/trigger-max/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # loop-invert: which loops are inverted and which are left alone.
        add_test(NAME loop-invert
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/loop-invert/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # loop-unroll: which counted loops are unrolled and which are left alone.
        add_test(NAME loop-unroll
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/loop-unroll/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # loop-index: which loops get their base folded into the counter.
        add_test(NAME loop-index
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/loop-index/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # loop-unroll-partial: guarded main loop + remainder, and what is left alone.
        add_test(NAME loop-unroll-partial
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/loop-unroll-partial/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # --profile: hot loops get more unrolling, cold ones none.
        add_test(NAME profile-loops
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/profile-loops/run.sh"
                         "$<TARGET_FILE:v32opt>")
        # No pass may write a register its input did not (clobbered-register lint).
        add_test(NAME callee-save-lint
                 COMMAND "${V32OPT_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/testing/lint/run.sh"
                         "$<TARGET_FILE:v32opt>")
    endif()
endif()

# ----------------------------------------------------------------------------
#   DEFINE THE PACKAGE CREATION WITH CPACK
# ----------------------------------------------------------------------------

# `cpack`  (from  the build  directory)  makes  binary packages,  as  the
# Vircon32  DevTools do:  .deb/.rpm/.tar.gz on  Linux, .tar.gz  on macOS,
# .zip on Windows.  Packages carry the full version string  in their file
# name; the package-manager version is the numeric YYYY.MM.DD date.
#
set(CPACK_PACKAGE_NAME "v32opt")
set(CPACK_PACKAGE_VENDOR "Matthew Haas")
set(CPACK_PACKAGE_CONTACT "Matthew Haas")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Assembly optimizer for the Vircon32 fantasy console")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/wedge1020/v32opt")
set(CPACK_PACKAGE_FILE_NAME "v32opt-${V32OPT_VERSION}-${TARGET_OS}${TARGET_BITS}")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")

if(TARGET_OS STREQUAL "linux")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr/local")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Matthew Haas")
    set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
    set(CPACK_RPM_PACKAGE_GROUP "Development/Tools")
    set(CPACK_RPM_PACKAGE_AUTOREQ ON)
    set(CPACK_GENERATOR "TGZ")
    find_program(V32OPT_DPKG_DEB dpkg-deb)
    if(V32OPT_DPKG_DEB)
        list(APPEND CPACK_GENERATOR "DEB")
    endif()
    find_program(V32OPT_RPMBUILD rpmbuild)
    if(V32OPT_RPMBUILD)
        list(APPEND CPACK_GENERATOR "RPM")
    endif()
elseif(TARGET_OS STREQUAL "windows")
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()

include(CPack)
