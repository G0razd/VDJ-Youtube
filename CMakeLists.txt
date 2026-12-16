cmake_minimum_required(VERSION 3.10)
project(YoutubePlugin)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Source files
set(SOURCES
    vdjYoutube.cpp
    vdjYoutube.h
    ytDlp.cpp
    ytDlp.h
    vdjOnlineSource.h
    vdjPlugin8.h
    YoutubePlugin.rc
)

add_library(YoutubePlugin SHARED ${SOURCES})

# Defines for Windows
if(WIN32)
    target_compile_definitions(YoutubePlugin PRIVATE WIN32 _WINDOWS)
endif()

include(CTest)
if(BUILD_TESTING AND WIN32)
    add_executable(ytDlpTests tests/ytDlpTests.cpp ytDlp.cpp)
    add_executable(fakeYtDlp tests/fakeYtDlp.cpp)
    add_executable(pluginTests tests/pluginTests.cpp)
    add_executable(pluginProbe tests/pluginProbe.cpp)

    add_test(NAME ytDlp COMMAND ytDlpTests)
    add_test(NAME plugin COMMAND pluginTests $<TARGET_FILE:YoutubePlugin> $<TARGET_FILE:fakeYtDlp>)
    set_tests_properties(plugin PROPERTIES TIMEOUT 120)
endif()
