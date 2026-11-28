cmake_minimum_required(VERSION 3.16)
project(mhnet VERSION 0.1.0 LANGUAGES CXX)

add_library(mhnet STATIC src/identity.cpp src/registry.cpp src/room.cpp src/lobby_codec.cpp
    src/pro_protocol.cpp src/pro_control.cpp src/transport_types.cpp src/pdp_transport.cpp
    src/ptp_transport.cpp src/gameplay_framer.cpp src/session.cpp)
target_include_directories(mhnet PUBLIC include)
target_compile_features(mhnet PUBLIC cxx_std_17)
set_target_properties(mhnet PROPERTIES CXX_EXTENSIONS OFF)

function(mhnet_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    endif()
endfunction()
mhnet_warnings(mhnet)

include(CTest)
if(BUILD_TESTING)
    foreach(suite identity registry room lobby_codec pro_protocol pro_control pdp_transport ptp_transport session integration)
        add_executable(mhnet_${suite}_tests tests/${suite}_tests.cpp)
        target_link_libraries(mhnet_${suite}_tests PRIVATE mhnet)
        set_target_properties(mhnet_${suite}_tests PROPERTIES CXX_EXTENSIONS OFF)
        mhnet_warnings(mhnet_${suite}_tests)
        add_test(NAME mhnet.${suite} COMMAND mhnet_${suite}_tests)
    endforeach()
endif()
