cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE
    src/plugin-main.cpp
    src/restreamer-dock.cpp
    src/restreamer-dock.hpp
)

if(NOT TARGET OBS::libobs)
    find_package(libobs REQUIRED)
endif()
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)
target_compile_features(${CMAKE_PROJECT_NAME} PRIVATE cxx_std_17)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    PLUGIN_VERSION="${PROJECT_VERSION}"
)

if(ENABLE_FRONTEND_API AND ENABLE_QT)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::frontend-api Qt6::Widgets Qt6::Network)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PROJECTBW_DOCK_ENABLED=1)
endif()

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
