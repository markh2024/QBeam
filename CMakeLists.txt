cmake_minimum_required(VERSION 3.19)
project(QBeam VERSION 0.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Sql)
add_executable(qbeam main.cpp mainwindow.cpp mainwindow.h mainwindow.ui
    aboutdialog.cpp aboutdialog.h
    sqlconsole.cpp sqlconsole.h)
# photo compiled into the program as :/MeLatest.png
qt_add_resources(qbeam photos PREFIX "/" FILES MeLatest.png)
target_link_libraries(qbeam PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql)
set_target_properties(qbeam PROPERTIES WIN32_EXECUTABLE ON)

# Saved passwords need QtKeychain; without it QBeam just asks each time
find_package(Qt6Keychain QUIET)
if(Qt6Keychain_FOUND)
    target_link_libraries(qbeam PRIVATE qt6keychain)
    target_compile_definitions(qbeam PRIVATE HAVE_KEYCHAIN)
endif()
