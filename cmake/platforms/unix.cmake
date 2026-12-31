# Unix specific settings (this includes macOS and emscripten)

if(NOT UNIX)
    return()
endif()

list(APPEND SYSTEM_PLATFORM_SOURCES ${SOURCE_DIR}/sys/sys_unix.c)

if(EMSCRIPTEN)
    list(APPEND SYSTEM_PLATFORM_SOURCES ${SOURCE_DIR}/sys/con_passive.c)
else()
    list(APPEND SYSTEM_PLATFORM_SOURCES ${SOURCE_DIR}/sys/con_tty.c)
endif()

#if(USE_HTTP)
#    list(APPEND CLIENT_PLATFORM_SOURCES ${SOURCE_DIR}/client/cl_http_curl.c)
#endif()

list(APPEND COMMON_LIBRARIES
    ${CMAKE_DL_LIBS}    # Dynamic loader
    m                   # Math library
)

list(APPEND SYSTEM_PLATFORM_SOURCES ${SOURCE_DIR}/sys/new/sys_unix_new.c)

# Backtraces are provided by libc on some platforms, libexecinfo on
# others, and neither on a stock musl installation.
include(CheckSymbolExists)
check_symbol_exists(backtrace_symbols "execinfo.h" HAVE_LIBC_BACKTRACE)
if(NOT HAVE_LIBC_BACKTRACE)
    include(CMakePushCheckState)
    cmake_push_check_state()
    set(CMAKE_REQUIRED_LIBRARIES execinfo)
    check_symbol_exists(backtrace_symbols "execinfo.h" HAVE_LIBEXECINFO_BACKTRACE)
    cmake_pop_check_state()
    if(HAVE_LIBEXECINFO_BACKTRACE)
        list(APPEND CLIENT_LIBRARIES execinfo)
        list(APPEND SERVER_LIBRARIES execinfo)
    endif()
endif()
if(HAVE_LIBC_BACKTRACE OR HAVE_LIBEXECINFO_BACKTRACE)
    set_property(SOURCE ${SOURCE_DIR}/sys/new/sys_unix_new.c APPEND PROPERTY COMPILE_DEFINITIONS HAVE_EXECINFO)
endif()

find_package(Threads)
list(APPEND COMMON_LIBRARIES ${CMAKE_DL_LIBS} ${CMAKE_THREAD_LIBS_INIT})

#
# Setup the installation directory
#
set(CMAKE_DEFAULT_INSTALL_RUNTIME_DIR lib${CMAKE_LIB_SUFFIX})
set(BIN_INSTALL_SUBDIR ${CMAKE_PROJECT_NAME})
set(LIB_INSTALL_SUBDIR ${CMAKE_PROJECT_NAME})
