# -----------------------
# Google Test Configuration
# -----------------------

# Download and build Google Test
include(FetchContent)
include(GoogleTest)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0
)

# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

# -----------------------
# Test executable
# -----------------------

add_executable(WsDispatcher_tests
    test_main.cpp
    test_example.cpp
    test_session.cpp
)

target_link_libraries(WsDispatcher_tests
    PRIVATE
        WsDispatcher::WsDispatcher
        gtest_main
)

target_include_directories(WsDispatcher_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../inc
)

# Enable testing
enable_testing()

# Register tests with CTest
gtest_discover_tests(WsDispatcher_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)
