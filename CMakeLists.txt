cmake_minimum_required(VERSION 3.16)
project(subtec-app-superbuild NONE)

include(ExternalProject)
include(GNUInstallDirs)

set(SUBTEC_COMPONENTS "all" CACHE STRING
    "Subtec components to build (all, or a comma/semicolon-separated list)")
option(SUBTEC_BUILD_RDK_REFERENCE "Enable RDK reference build options" OFF)
option(SUBTEC_WITH_OPENGL "Enable OpenGL support where available" OFF)
option(SUBTEC_WITH_WESTEROS "Enable Westeros support in subttxrend-gfx" OFF)
option(SUBTEC_INSTALL_APP_CONFIG "Install the subttxrend-app config file" ON)

set(_subtec_all_components
    subttxrend-common
    subttxrend-protocol
    subttxrend-gfx
    subttxrend-dbus
    subttxrend-socksrc
    dvbsubdecoder
    ttxdecoder
    subttxrend-dvbsub
    subttxrend-ttxt
    subttxrend-webvtt
    subttxrend-ttml
    subttxrend-scte
    subttxrend-cc
    subttxrend-ctrl
    subttxrend-app
)

# Component dependencies. The build adds them recursively.
set(_subtec_deps_dvbsubdecoder subttxrend-common)
set(_subtec_deps_subttxrend-app
    subttxrend-ctrl subttxrend-common subttxrend-protocol
    subttxrend-socksrc subttxrend-dbus subttxrend-gfx
    subttxrend-dvbsub subttxrend-scte subttxrend-cc
    subttxrend-ttxt subttxrend-ttml subttxrend-webvtt)
set(_subtec_deps_subttxrend-cc
    subttxrend-common subttxrend-gfx subttxrend-protocol)
set(_subtec_deps_subttxrend-common)
set(_subtec_deps_subttxrend-ctrl
    subttxrend-common subttxrend-protocol subttxrend-socksrc
    subttxrend-dbus subttxrend-gfx subttxrend-dvbsub
    subttxrend-scte subttxrend-cc subttxrend-ttxt
    subttxrend-ttml subttxrend-webvtt)
set(_subtec_deps_subttxrend-dbus subttxrend-common)
set(_subtec_deps_subttxrend-dvbsub
    subttxrend-common subttxrend-gfx dvbsubdecoder)
set(_subtec_deps_subttxrend-gfx subttxrend-common)
set(_subtec_deps_subttxrend-protocol subttxrend-common)
set(_subtec_deps_subttxrend-scte
    subttxrend-common subttxrend-gfx subttxrend-protocol)
set(_subtec_deps_subttxrend-socksrc
    subttxrend-common subttxrend-protocol)
set(_subtec_deps_subttxrend-ttml
    subttxrend-common subttxrend-gfx)
set(_subtec_deps_subttxrend-ttxt
    subttxrend-common subttxrend-gfx ttxdecoder)
set(_subtec_deps_subttxrend-webvtt
    subttxrend-common subttxrend-gfx)
set(_subtec_deps_ttxdecoder subttxrend-common)

# Use "all" or list components separated by commas, semicolons, or spaces.
# Dependencies of the selected components are added automatically.
if(SUBTEC_COMPONENTS STREQUAL "all")
    set(_subtec_requested_components ${_subtec_all_components})
else()
    string(REPLACE "," ";" _subtec_requested_components "${SUBTEC_COMPONENTS}")
    string(REPLACE " " ";" _subtec_requested_components "${_subtec_requested_components}")
endif()

if(NOT _subtec_requested_components)
    message(FATAL_ERROR "SUBTEC_COMPONENTS must be 'all' or a non-empty component list")
endif()

function(_subtec_add_component_and_dependencies component)
    if(NOT component IN_LIST _subtec_all_components)
        message(FATAL_ERROR "Unknown subtec component '${component}'")
    endif()

    get_property(_enabled GLOBAL PROPERTY SUBTEC_ENABLED_COMPONENTS)
    if(component IN_LIST _enabled)
        return()
    endif()

    set_property(GLOBAL APPEND PROPERTY SUBTEC_ENABLED_COMPONENTS "${component}")
    set(_dependency_variable "_subtec_deps_${component}")
    foreach(_dependency IN LISTS ${_dependency_variable})
        _subtec_add_component_and_dependencies("${_dependency}")
    endforeach()
endfunction()

foreach(_component IN LISTS _subtec_requested_components)
    string(STRIP "${_component}" _component)
    _subtec_add_component_and_dependencies("${_component}")
endforeach()

get_property(_subtec_enabled_components GLOBAL PROPERTY SUBTEC_ENABLED_COMPONENTS)
message(STATUS "Requested Subtec components: ${_subtec_requested_components}")
message(STATUS "Subtec components to build: ${_subtec_enabled_components}")

if(NOT CMAKE_TOOLCHAIN_FILE OR NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    message(FATAL_ERROR "A valid CMAKE_TOOLCHAIN_FILE is required for the component builds")
endif()

set(_subtec_stage "${CMAKE_BINARY_DIR}/subtec-stage")
set(_subtec_pkgconfig_path
    "${_subtec_stage}${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/pkgconfig:${_subtec_stage}${CMAKE_INSTALL_PREFIX}/lib/pkgconfig:${_subtec_stage}${CMAKE_INSTALL_PREFIX}/share/pkgconfig:$ENV{PKG_CONFIG_PATH}")
set(_subtec_child_toolchain "${CMAKE_BINARY_DIR}/subtec-child-toolchain.cmake")

# Stage component outputs for CMake and pkg-config.
file(WRITE "${_subtec_child_toolchain}"
    "include(\"${CMAKE_TOOLCHAIN_FILE}\")\n")
foreach(_prefix IN LISTS CMAKE_PREFIX_PATH)
    string(REPLACE "\\" "\\\\" _prefix_escaped "${_prefix}")
    string(REPLACE "\"" "\\\"" _prefix_escaped "${_prefix_escaped}")
    file(APPEND "${_subtec_child_toolchain}"
        "list(APPEND CMAKE_PREFIX_PATH \"${_prefix_escaped}\")\n")
endforeach()
file(APPEND "${_subtec_child_toolchain}"
    "list(PREPEND CMAKE_FIND_ROOT_PATH \"${_subtec_stage}\")\n"
    "list(PREPEND CMAKE_PREFIX_PATH \"${_subtec_stage}${CMAKE_INSTALL_PREFIX}\")\n")

set(_subtec_common_child_args
    "-DCMAKE_TOOLCHAIN_FILE=${_subtec_child_toolchain}"
    "-DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}"
    "-DCMAKE_INSTALL_LIBDIR=${CMAKE_INSTALL_LIBDIR}")

foreach(_variable CMAKE_BUILD_TYPE CMAKE_C_FLAGS CMAKE_CXX_FLAGS
        CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS)
    if(DEFINED ${_variable})
        list(APPEND _subtec_common_child_args "-D${_variable}=${${_variable}}")
    endif()
endforeach()

function(_subtec_add_external_component component)
    set(_component_options ${_subtec_common_child_args})

    if(SUBTEC_BUILD_RDK_REFERENCE AND component MATCHES "^(subttxrend-common|subttxrend-ttml)$")
        list(APPEND _component_options "-DBUILD_RDK_REFERENCE=ON")
    endif()
    if(SUBTEC_WITH_OPENGL AND component MATCHES "^(subttxrend-cc|subttxrend-dvbsub|subttxrend-gfx|subttxrend-scte|subttxrend-ttxt)$")
        list(APPEND _component_options "-DWITH_OPENGL=ON")
    endif()
    if(SUBTEC_WITH_WESTEROS AND component STREQUAL "subttxrend-gfx")
        list(APPEND _component_options "-DWITH_WESTEROS=ON")
    endif()
    if(component STREQUAL "subttxrend-app")
        if(SUBTEC_INSTALL_APP_CONFIG)
            list(APPEND _component_options "-DINSTALL_CONFIG_FILE=ON")
        else()
            list(APPEND _component_options "-DINSTALL_CONFIG_FILE=OFF")
        endif()
    endif()

    set(_dependency_variable "_subtec_deps_${component}")
    set(_external_dependencies)
    foreach(_dependency IN LISTS ${_dependency_variable})
        if(_dependency IN_LIST _subtec_enabled_components)
            list(APPEND _external_dependencies "${_dependency}")
        endif()
    endforeach()

    set(_external_project_args
        SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${component}"
        BINARY_DIR "${CMAKE_BINARY_DIR}/components/${component}"
        DOWNLOAD_COMMAND ""
        UPDATE_COMMAND ""
        PATCH_COMMAND ""
        CONFIGURE_COMMAND
            "${CMAKE_COMMAND}" -E env "PKG_CONFIG_PATH=${_subtec_pkgconfig_path}"
            "${CMAKE_COMMAND}" -G "${CMAKE_GENERATOR}"
            -S "<SOURCE_DIR>" -B "<BINARY_DIR>" ${_component_options}
        BUILD_COMMAND
            "${CMAKE_COMMAND}" -E env "PKG_CONFIG_PATH=${_subtec_pkgconfig_path}"
            "${CMAKE_COMMAND}" --build "<BINARY_DIR>"
        INSTALL_COMMAND
            "${CMAKE_COMMAND}" -E env "DESTDIR=${_subtec_stage}" "PKG_CONFIG_PATH=${_subtec_pkgconfig_path}"
            "${CMAKE_COMMAND}" --build "<BINARY_DIR>" --target install
        LOG_CONFIGURE ON
        LOG_BUILD ON
        LOG_INSTALL ON
    )
    if(_external_dependencies)
        list(APPEND _external_project_args DEPENDS ${_external_dependencies})
    endif()
    ExternalProject_Add("${component}" ${_external_project_args})
endfunction()

foreach(_component IN LISTS _subtec_all_components)
    if(_component IN_LIST _subtec_enabled_components)
        _subtec_add_external_component("${_component}")
    endif()
endforeach()

install(DIRECTORY "${_subtec_stage}${CMAKE_INSTALL_PREFIX}/"
    DESTINATION "${CMAKE_INSTALL_PREFIX}" OPTIONAL)
install(DIRECTORY "${_subtec_stage}/etc/" DESTINATION "/etc" OPTIONAL)
