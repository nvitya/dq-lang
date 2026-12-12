cmake_minimum_required(VERSION 3.10)
project(DqComp VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Choose the type of build." FORCE)
endif()

include(CheckCXXSourceCompiles)
include(GNUInstallDirs)

find_library(DQ_STDCXXEXP_LIBRARY stdc++exp)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND DQ_STDCXXEXP_LIBRARY)
  set(CMAKE_REQUIRED_LIBRARIES "${DQ_STDCXXEXP_LIBRARY}")
endif()
unset(DQ_HAVE_STD_PRINT CACHE)
check_cxx_source_compiles([=[
  #include <print>
  int main()
  {
    std::print("ok");
    return 0;
  }
]=] DQ_HAVE_STD_PRINT)
unset(CMAKE_REQUIRED_LIBRARIES)

if(NOT DQ_HAVE_STD_PRINT)
  message(FATAL_ERROR
    "DQ requires C++23 std::print support. "
    "On Ubuntu 24.04, the default GCC 13/libstdc++ does not provide <print>; "
    "install GCC 14 or newer and reconfigure, for example with "
    "CC=gcc-14 CXX=g++-14 cmake .")
endif()

if(CMAKE_CROSSCOMPILING)
  # For cross-builds, place binaries in a bin/ folder within the cross build directory
  set(DQ_BUILD_DIR "${CMAKE_BINARY_DIR}/bin")
else()
  # Keep the user-visible binaries in ./build even for in-source builds.
  set(DQ_BUILD_DIR "${CMAKE_SOURCE_DIR}/build")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${DQ_BUILD_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${DQ_BUILD_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${DQ_BUILD_DIR}")

if(CMAKE_CONFIGURATION_TYPES)
  foreach(cfg ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER "${cfg}" cfg_upper)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${cfg_upper} "${DQ_BUILD_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${cfg_upper} "${DQ_BUILD_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${cfg_upper} "${DQ_BUILD_DIR}")
  endforeach()
endif()

set(DQ_TOOL_INSTALL_DIR bin)
if(UNIX)
  set(DQ_TOOL_INSTALL_DIR lib/dq/bin)
endif()

add_subdirectory(compiler build/compiler)
add_subdirectory(autotest/atrunner build/autotest/atrunner)

set(DQ_PKG_PROJECT "${CMAKE_SOURCE_DIR}/pkgtool/dq-pkg.dqproj")
set(DQ_PKG_EXECUTABLE "${DQ_BUILD_DIR}/dq-pkg${CMAKE_EXECUTABLE_SUFFIX}")
set(DQ_PKG_COMPILER "$<TARGET_FILE:dq-comp>")
set(DQ_PKG_ARGS --pkg-path "${CMAKE_SOURCE_DIR}/stdpkg")
if(CMAKE_CROSSCOMPILING)
  set(DQ_HOST_COMPILER_NAME dq-comp)
  if(CMAKE_HOST_WIN32)
    set(DQ_HOST_COMPILER_NAME dq-comp.exe)
  endif()
  set(DQ_HOST_COMPILER "${CMAKE_SOURCE_DIR}/build/${DQ_HOST_COMPILER_NAME}" CACHE FILEPATH
    "Native DQ compiler used to cross-build dq-pkg")
  set(DQ_PKG_COMPILER "${DQ_HOST_COMPILER}")

  if(WIN32)
    set(DQ_PKG_PROJECT "${CMAKE_SOURCE_DIR}/pkgtool/dq-pkg-windows.dqproj")
    if(DQ_MINGW_ROOT)
      set(DQ_PKG_COMPILER "${CMAKE_COMMAND}" -E env "DQ_MINGW_ROOT=${DQ_MINGW_ROOT}" "${DQ_HOST_COMPILER}")
    endif()
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
      list(APPEND DQ_PKG_ARGS --target=arm64-linux)
    elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm")
      list(APPEND DQ_PKG_ARGS --target=armhf-linux)
    elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "riscv64")
      list(APPEND DQ_PKG_ARGS --target=rv64g-linux)
    else()
      list(APPEND DQ_PKG_ARGS "--target=${CMAKE_SYSTEM_PROCESSOR}-linux")
    endif()
  endif()
  if(CMAKE_SYSROOT)
    list(APPEND DQ_PKG_ARGS --sysroot "${CMAKE_SYSROOT}")
  endif()
endif()

# dq-comp tracks the project's standard packages and module dependencies itself.
add_custom_target(dq-pkg ALL
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${DQ_BUILD_DIR}"
  COMMAND ${DQ_PKG_COMPILER} ${DQ_PKG_ARGS} --build-root "${CMAKE_BINARY_DIR}/build/pkgtool"
    -o "${DQ_PKG_EXECUTABLE}" "${DQ_PKG_PROJECT}"
  BYPRODUCTS "${DQ_PKG_EXECUTABLE}"
  VERBATIM
)
install(PROGRAMS "${DQ_PKG_EXECUTABLE}" DESTINATION "${DQ_TOOL_INSTALL_DIR}")

if(UNIX)
  # Keep the tools beside their supporting files and expose relocatable links.
  install(CODE [[
    file(MAKE_DIRECTORY "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin")
    foreach(tool dq-comp dq-run dq-atrun dq-pkg)
      execute_process(
        COMMAND "${CMAKE_COMMAND}" -E create_symlink "../lib/dq/bin/${tool}"
          "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin/${tool}"
        RESULT_VARIABLE link_result
        ERROR_VARIABLE link_error
      )
      if(NOT link_result EQUAL 0)
        message(FATAL_ERROR "Cannot install ${tool} symlink: ${link_error}")
      endif()
      list(APPEND CMAKE_INSTALL_MANIFEST_FILES "${CMAKE_INSTALL_PREFIX}/bin/${tool}")
    endforeach()
  ]])
endif()

install(DIRECTORY "${CMAKE_SOURCE_DIR}/stdpkg/"
  DESTINATION lib/dq/stdpkg
  FILES_MATCHING
    PATTERN "*.dq"
    PATTERN "*.dqh"
    PATTERN "*.dqi"
    PATTERN ".dqbuild" EXCLUDE
)

install(DIRECTORY "${CMAKE_SOURCE_DIR}/gcclibs/"
  DESTINATION lib/dq/gcclibs
)

set(DQ_GDB_SYSTEM_INIT_DIR "/etc/gdb/gdbinit.d" CACHE PATH
  "GDB system-wide initialization directory; empty disables auto-loading"
)
set(DQ_GDB_PRINTERS_INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/dq/gdb")
set(DQ_GDB_PRINTERS_FILE
  "${CMAKE_INSTALL_FULL_DATADIR}/dq/gdb/dq_printers.py"
)

configure_file(
  "${CMAKE_SOURCE_DIR}/tools/gdb/dq_gdbinit.py"
  "${DQ_BUILD_DIR}/dq_gdbinit.py"
  @ONLY
)

install(FILES "${CMAKE_SOURCE_DIR}/tools/gdb/dq_printers.py"
  DESTINATION "${DQ_GDB_PRINTERS_INSTALL_DIR}"
)

if(DQ_GDB_SYSTEM_INIT_DIR)
  install(FILES "${DQ_BUILD_DIR}/dq_gdbinit.py"
    DESTINATION "${DQ_GDB_SYSTEM_INIT_DIR}"
  )
endif()

set(DQ_AUTOTEST_COMMAND "$<TARGET_FILE:dq-atrun>" -c "$<TARGET_FILE:dq-comp>" -r autotest/tests)

add_custom_target(cleantest
  COMMAND ${DQ_AUTOTEST_COMMAND} --clean-only
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  USES_TERMINAL
)

add_custom_target(autotest
  COMMAND ${DQ_AUTOTEST_COMMAND}
  DEPENDS dq-comp dq-atrun dq-inline-asm-test dq-projectfile-test
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  USES_TERMINAL
)

add_custom_target(autotest_O0
  COMMAND ${DQ_AUTOTEST_COMMAND} -O0
  DEPENDS dq-comp dq-atrun dq-inline-asm-test dq-projectfile-test
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  USES_TERMINAL
)

add_custom_target(test
  COMMAND ${DQ_AUTOTEST_COMMAND} --clean
  DEPENDS dq-comp dq-atrun dq-inline-asm-test dq-projectfile-test
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  USES_TERMINAL
)

add_custom_target(test_O0
  COMMAND ${DQ_AUTOTEST_COMMAND} --clean -O0
  DEPENDS dq-comp dq-atrun dq-inline-asm-test dq-projectfile-test
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  USES_TERMINAL
)

add_custom_target(check
  DEPENDS autotest
)

add_custom_target(comptest
  DEPENDS autotest
)

# Explicit opt-in: no Wine or Windows toolchain dependency in normal tests.
add_custom_target(test-windows
  COMMAND python3 "${CMAKE_SOURCE_DIR}/tools/test-windows.py" --compiler "$<TARGET_FILE:dq-comp>"
  DEPENDS dq-comp
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  USES_TERMINAL
  VERBATIM
)
