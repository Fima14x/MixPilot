cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)
project(MixPilotEngine LANGUAGES CXX)

# Keep the small native engine self-contained on Windows; it does not require
# users to install the Visual C++ runtime separately.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mixpilot_engine STATIC
    src/MixerEngine.cpp
)
set_target_properties(mixpilot_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(mixpilot_engine PUBLIC include)
if(MSVC)
    target_compile_options(mixpilot_engine PRIVATE /W4 /permissive-)
else()
    target_compile_options(mixpilot_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(mixpilot_native SHARED
    src/MixPilotNative.cpp
    src/WasapiDevices.cpp
    src/WasapiAudioHost.cpp
)
target_include_directories(mixpilot_native PUBLIC include)
target_link_libraries(mixpilot_native PRIVATE mixpilot_engine)
if(WIN32)
    # Core Audio COM APIs and MMCSS audio-thread scheduling.
    target_link_libraries(mixpilot_native PRIVATE ole32 propsys avrt)
endif()
target_compile_definitions(mixpilot_native PRIVATE MIXPILOT_NATIVE_EXPORTS)
set_target_properties(mixpilot_native PROPERTIES OUTPUT_NAME "MixPilotNative")

add_executable(mixpilot_engine_tests tests/MixerEngineTests.cpp)
target_link_libraries(mixpilot_engine_tests PRIVATE mixpilot_engine)

add_executable(mixpilot_routing_tests tests/AudioRoutingTests.cpp)
target_include_directories(mixpilot_routing_tests PRIVATE include)

add_executable(mixpilot_native_tests tests/NativeApiTests.cpp)
target_include_directories(mixpilot_native_tests PRIVATE include)
target_link_libraries(mixpilot_native_tests PRIVATE mixpilot_native)

enable_testing()
add_test(NAME mixpilot_engine_tests COMMAND mixpilot_engine_tests)
add_test(NAME mixpilot_routing_tests COMMAND mixpilot_routing_tests)
add_test(NAME mixpilot_native_tests COMMAND mixpilot_native_tests)
