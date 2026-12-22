cmake_minimum_required(VERSION 3.20)

project(Ws-Dispatcher
    VERSION 1.0.4
    DESCRIPTION "Asynchronous C++ WebSocket server runtime with thread pool"
    LANGUAGES CXX
)

# -----------------------
# Options
# -----------------------
# Examples are on by default, except when this project is pulled into another one.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(WSDISPATCHER_IS_TOP_LEVEL ON)
else()
    set(WSDISPATCHER_IS_TOP_LEVEL OFF)
endif()

option(WSDISPATCHER_BUILD_EXAMPLES "Build examples" ${WSDISPATCHER_IS_TOP_LEVEL})
option(WSDISPATCHER_BUILD_TESTS "Build tests (downloads GoogleTest)" OFF)
# option(WSDISPATCHER_BUILD_SHARED "Build shared library" OFF)

# -----------------------
# C++ standard
# -----------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# -----------------------
# Dependencies
# -----------------------
# Header-only use. Boost.System's compiled stub no longer exists as of Boost 1.89.
find_package(Boost 1.80 REQUIRED)
find_package(Threads REQUIRED)

# -----------------------
# Library target
# -----------------------
set(WSDISPATCHER_SOURCES
    src/session.cpp
)

add_library(WsDispatcher ${WSDISPATCHER_SOURCES})

# if(WSDISPATCHER_BUILD_SHARED)
    # add_library(WsDispatcher SHARED ${WSDISPATCHER_SOURCES})
# else()
    # add_library(WsDispatcher STATIC ${WSDISPATCHER_SOURCES})
# endif()

add_library(WsDispatcher::WsDispatcher ALIAS WsDispatcher)

# -----------------------
# Include paths
# -----------------------
target_include_directories(WsDispatcher
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inc>
        $<INSTALL_INTERFACE:inc>
)

# Included headers with library
# set(WSDISPATCHER_HEADERS
#     src/server.hpp
# )

# install(FILES WSDISPATCHER_HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
# install(EXPORT WsDispatcherTargets
#     FILE WsDispatcherTargets.cmake
#     NAMESPACE WsDispatcher::
#     DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/WsDispatcher
# )

# include(CMakePackageConfigHelpers)

# configure_package_config_file(${CMAKE_CURRENT_SOURCE_DIR}/Config.cmake.in
#     "${CMAKE_CURRENT_BINARY_DIR}/WsDispatcher.cmake"
#     INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/WsDispatcher
# )

# -----------------------
# Link libraries
# -----------------------
target_link_libraries(WsDispatcher
    PUBLIC
        Boost::headers
        Threads::Threads
)

# -----------------------
# Compile options
# -----------------------
target_compile_features(WsDispatcher PUBLIC cxx_std_20)

target_compile_options(WsDispatcher
    PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
)

# -----------------------
# Examples
# -----------------------
if(WSDISPATCHER_BUILD_EXAMPLES)
    add_executable(echo examples/echo_server.cpp)
    target_link_libraries(echo PRIVATE WsDispatcher::WsDispatcher)
endif()

# -----------------------
# Tests
# -----------------------
if(WSDISPATCHER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
