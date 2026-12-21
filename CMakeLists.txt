# Builds the Windows desktop application and its isolated Qt tests.
cmake_minimum_required(VERSION 3.21)
project(LimitTimer VERSION 1.0.0 LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOMOC ON)
if(NOT WIN32)
    message(FATAL_ERROR "Limit Timer requires the Windows Shell and process APIs.")
endif()
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Concurrent Network)
include(CTest)
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
if(MSVC)
    add_compile_options(/utf-8 /permissive-)
else()
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall>)
endif()

add_library(timer_core STATIC
    src/timer/UsageTracker.cpp
    src/storage/StateStore.cpp
    src/windows/AppCatalog.cpp
    src/windows/ProcessMonitor.cpp
    src/ui/TimerEditor.cpp
    src/ui/MainWindow.cpp
    src/notifications/Reminders.cpp
    src/app/AppController.cpp
    src/app/SingleInstance.cpp
    src/windows/StartupManager.cpp
)
target_include_directories(timer_core PUBLIC src)
target_link_libraries(timer_core PUBLIC Qt6::Widgets Qt6::Concurrent Qt6::Network
    ole32 shell32 uuid user32 gdi32 wtsapi32 propsys advapi32)

add_executable(LimitTimer WIN32 src/main.cpp resources/app.rc resources/app.qrc)
target_link_libraries(LimitTimer PRIVATE timer_core)
target_include_directories(LimitTimer PRIVATE resources)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(timer_tests tests/TimerTests.cpp)
    target_link_libraries(timer_tests PRIVATE timer_core Qt6::Test)
    add_test(NAME timing_and_storage COMMAND timer_tests)
    add_executable(process_fixture tests/ProcessFixture.cpp)
    add_executable(widget_tests tests/WidgetTests.cpp resources/app.qrc)
    add_dependencies(widget_tests process_fixture)
    target_link_libraries(widget_tests PRIVATE timer_core Qt6::Test)
    add_test(NAME widget_behaviour COMMAND widget_tests)
    set_tests_properties(widget_behaviour PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
