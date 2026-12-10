cmake_minimum_required(VERSION 3.22)
project(OpenRider VERSION 0.1.0 LANGUAGES C CXX)

option(OPENRIDER_BUILD_PLUGIN "Build the JUCE plug-in" ON)
option(OPENRIDER_BUILD_STANDALONE "Also build a standalone app" OFF)

include(CTest)
if(BUILD_TESTING)
    add_executable(OpenRiderCoreTests Tests/RiderTests.cpp)
    target_compile_features(OpenRiderCoreTests PRIVATE cxx_std_17)
    add_test(NAME OpenRiderCoreTests COMMAND OpenRiderCoreTests)
endif()

if(NOT OPENRIDER_BUILD_PLUGIN)
    return()
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 29396c22c93392d6738e021b83196283d6e4d850
)
FetchContent_Declare(ReaperSDK
    GIT_REPOSITORY https://github.com/justinfrankel/reaper-sdk.git
    GIT_TAG 61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9
)
FetchContent_MakeAvailable(JUCE ReaperSDK)

set(formats VST3)
if(APPLE)
    list(APPEND formats AU)
endif()
if(OPENRIDER_BUILD_STANDALONE)
    list(APPEND formats Standalone)
endif()

juce_add_plugin(OpenRider
    COMPANY_NAME "OpenRider"
    BUNDLE_ID "org.openrider.plugin"
    PLUGIN_MANUFACTURER_CODE Opnr
    PLUGIN_CODE ORdr
    PRODUCT_NAME "OpenRider"
    FORMATS ${formats}
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD TRUE
)

target_sources(OpenRider PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ReaperWriter.cpp)
target_include_directories(OpenRider SYSTEM PRIVATE "${reapersdk_SOURCE_DIR}/sdk"
    "$<TARGET_PROPERTY:juce::juce_vst3_headers,INTERFACE_INCLUDE_DIRECTORIES>")
target_compile_features(OpenRider PRIVATE cxx_std_17)
target_compile_definitions(OpenRider PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(OpenRider
    PRIVATE juce::juce_audio_utils juce::juce_vst3_headers
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags
)
