cmake_minimum_required(VERSION 3.21)

project(
    ENSIARY
    VERSION 1.0.0
    DESCRIPTION "Desktop library management application"
    LANGUAGES CXX
)

include(CTest)
include(GNUInstallDirs)

option(ENSIARY_ENABLE_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
set(ENSIARY_QT_MAJOR "" CACHE STRING "Qt major version to use: empty for Qt 6 with a Qt 5 fallback")
set_property(CACHE ENSIARY_QT_MAJOR PROPERTY STRINGS "" 6 5)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(ENSIARY_QT_MAJOR STREQUAL "6")
    find_package(Qt6 REQUIRED COMPONENTS Core Widgets)
    set(QT_VERSION_MAJOR 6)
elseif(ENSIARY_QT_MAJOR STREQUAL "5")
    find_package(Qt5 REQUIRED COMPONENTS Core Widgets)
    set(QT_VERSION_MAJOR 5)
elseif(ENSIARY_QT_MAJOR STREQUAL "")
    find_package(Qt6 QUIET COMPONENTS Core Widgets)
    if(Qt6_FOUND)
        set(QT_VERSION_MAJOR 6)
    else()
        find_package(Qt5 REQUIRED COMPONENTS Core Widgets)
        set(QT_VERSION_MAJOR 5)
    endif()
else()
    message(FATAL_ERROR "ENSIARY_QT_MAJOR must be empty, 5, or 6")
endif()

add_library(ensiary_project_options INTERFACE)
target_compile_definitions(ensiary_project_options INTERFACE QT_DEPRECATED_WARNINGS)

if(MSVC)
    target_compile_options(ensiary_project_options INTERFACE /W4 /permissive-)
else()
    target_compile_options(ensiary_project_options INTERFACE -Wall -Wextra -Wpedantic)
endif()

if(ENSIARY_ENABLE_SANITIZERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(
            ensiary_project_options
            INTERFACE
                -fsanitize=address,undefined
                -fno-omit-frame-pointer
        )
        target_link_options(
            ensiary_project_options
            INTERFACE
                -fsanitize=address,undefined
                -fno-omit-frame-pointer
        )
    else()
        message(FATAL_ERROR "ENSIARY_ENABLE_SANITIZERS requires GCC or Clang")
    endif()
endif()

set(ENSIARY_DOMAIN_SOURCES
    src/models/resource.cpp
    src/models/resource.h
    src/models/book.cpp
    src/models/book.h
    src/models/article.cpp
    src/models/article.h
    src/models/thesis.cpp
    src/models/thesis.h
    src/models/digitalcontent.cpp
    src/models/digitalcontent.h
    src/models/user.cpp
    src/models/user.h
    src/models/loan.cpp
    src/models/loan.h
    src/models/reservation.cpp
    src/models/reservation.h
    src/services/library_manager.cpp
    src/services/library_manager.h
    src/services/persistence_service.cpp
    src/services/persistence_service.h
)

add_library(ensiary_domain STATIC ${ENSIARY_DOMAIN_SOURCES})
add_library(ENSIARY::domain ALIAS ensiary_domain)

target_include_directories(
    ensiary_domain
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/models>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/services>
)

target_link_libraries(
    ensiary_domain
    PUBLIC Qt${QT_VERSION_MAJOR}::Core
    PRIVATE ensiary_project_options
)

set(ENSIARY_GUI_SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    src/dialogs/resource_dialog.cpp
    src/dialogs/resource_dialog.h
    src/dialogs/user_dialog.cpp
    src/dialogs/user_dialog.h
    src/dialogs/user_loans_dialog.cpp
    src/dialogs/user_loans_dialog.h
    src/dialogs/reservation_management_dialog.cpp
    src/dialogs/reservation_management_dialog.h
    resources/resources.qrc
)

add_executable(ENSIARY ${ENSIARY_GUI_SOURCES})

target_compile_definitions(
    ENSIARY
    PRIVATE
        APP_NAME="ENSIARY"
        APP_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(
    ENSIARY
    PRIVATE
        ENSIARY::domain
        Qt${QT_VERSION_MAJOR}::Widgets
        ensiary_project_options
)

set_target_properties(
    ENSIARY
    PROPERTIES
        WIN32_EXECUTABLE TRUE
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "ENSIARY"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

if(BUILD_TESTING)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)

    add_executable(
        ensiary_domain_tests
        tests/domain_workflow_test.cpp
    )

    target_link_libraries(
        ensiary_domain_tests
        PRIVATE
            ENSIARY::domain
            Qt${QT_VERSION_MAJOR}::Test
            ensiary_project_options
    )

    add_test(NAME domain-workflows COMMAND ensiary_domain_tests)
    set_tests_properties(domain-workflows PROPERTIES TIMEOUT 30)
endif()

install(
    TARGETS ENSIARY
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(UNIX AND NOT APPLE)
    install(
        FILES resources/ENSIARY.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
    )
    install(
        FILES resources/ensiary.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/pixmaps
    )
endif()
