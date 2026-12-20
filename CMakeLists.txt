cmake_minimum_required(VERSION 3.21)
project(Corby VERSION 0.0.1 LANGUAGES C CXX)

option(CORBY_BUILD_TESTS "Build the client tests" ON)
set(CORBY_SERVER_LIBRARY "" CACHE FILEPATH "Server library to test the client against")

find_package(Threads REQUIRED)

# The client forwards to the server that the host process loads. Each
# predictor links its own static copy.
add_library(corby_client STATIC client/client.c)
add_library(Corby::client ALIAS corby_client)
set_target_properties(
    corby_client PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden
    C_STANDARD 23
    C_STANDARD_REQUIRED ON
)
target_compile_features(
    corby_client PUBLIC
    c_std_23
    cxx_std_20
)
target_include_directories(
    corby_client PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(
    corby_client PRIVATE
    Threads::Threads
    ${CMAKE_DL_LIBS}
)
target_compile_options(
    corby_client PRIVATE
    -Wall
    -Wextra
    -Werror
)

# Tests
if(CORBY_BUILD_TESTS)
    enable_testing()

    add_executable(corby_client_test tests/client.c)
    target_link_libraries(
        corby_client_test PRIVATE
        Corby::client
    )
    target_compile_options(
        corby_client_test PRIVATE
        -Wall
        -Wextra
        -Werror
    )
    add_test(NAME client_without_server COMMAND corby_client_test)

    if(CORBY_SERVER_LIBRARY)
        # Clients find the server by its versioned file name.
        if(APPLE)
            set(server "${CMAKE_CURRENT_BINARY_DIR}/libcorby.2.dylib")
        else()
            set(server "${CMAKE_CURRENT_BINARY_DIR}/libcorby.so.2")
        endif()
        add_custom_command(
            OUTPUT "${server}"
            COMMAND ${CMAKE_COMMAND} -E copy "${CORBY_SERVER_LIBRARY}" "${server}"
            DEPENDS "${CORBY_SERVER_LIBRARY}"
            VERBATIM
        )
        add_custom_target(corby_server_copy DEPENDS "${server}")
        add_executable(corby_client_server_test tests/client_server.c)
        target_link_libraries(corby_client_server_test PRIVATE Corby::client)
        target_compile_options(corby_client_server_test PRIVATE -Wall -Wextra -Werror)
        add_dependencies(corby_client_server_test corby_server_copy)
        add_test(NAME client_with_server COMMAND corby_client_server_test "${server}")

        add_executable(corby_cpp_server_test tests/cpp_server.cpp)
        target_link_libraries(corby_cpp_server_test PRIVATE Corby::client)
        target_compile_options(corby_cpp_server_test PRIVATE -Wall -Wextra -Werror)
        add_dependencies(corby_cpp_server_test corby_server_copy)
        add_test(NAME cpp_with_server COMMAND corby_cpp_server_test "${server}")
    endif()

    # Compiled only. Checks the headers and C++ wrappers in strict C23 and
    # C++20.
    add_library(
        corby_header_checks OBJECT
        tests/c_api.c
        tests/cpp_api.cpp
    )
    target_link_libraries(
        corby_header_checks PRIVATE
        Corby::client
    )
    set_target_properties(
        corby_header_checks PROPERTIES
        C_STANDARD 23
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
    target_compile_options(
        corby_header_checks PRIVATE
        -Wall
        -Wextra
        -Werror
    )
endif()
