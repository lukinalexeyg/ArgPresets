cmake_minimum_required(VERSION 3.16)

project(ArgPresets)

# Plugin metadata Version. Dependency versions stay the Qt Creator IDE_VERSION.
set(ARGPRESETS_VERSION "21.0.0" CACHE STRING
  "ArgPresets plugin Version written into plugin metadata. Independent of IDE_VERSION.")

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 COMPONENTS Widgets REQUIRED)
# Qt Creator 21's Utils / ProjectExplorer headers need Qt TaskTree (Qt 6.11+).
# Official Creator ships Qt6TaskTree.dll; many kits omit the TaskTree devel package.
find_package(Qt6 QUIET COMPONENTS TaskTree)
set(ARGPRESETS_TASKTREE_COMPAT OFF)
if(TARGET Qt6::TaskTree)
  get_target_property(_argpresets_tt_inc Qt6::TaskTree INTERFACE_INCLUDE_DIRECTORIES)
  if(NOT _argpresets_tt_inc)
    set(ARGPRESETS_TASKTREE_COMPAT ON)
  endif()
else()
  add_library(Qt6::TaskTree INTERFACE IMPORTED)
  set(ARGPRESETS_TASKTREE_COMPAT ON)
endif()

if(ARGPRESETS_TASKTREE_COMPAT)
  set(_tt_src "${PROJECT_SOURCE_DIR}/third_party/qttasktree/src/tasktree/qtasktree.h")
  if(NOT EXISTS "${_tt_src}")
    include(FetchContent)
    # Multi-arg Populate only fetches headers. The one-arg form is deprecated
    # (CMP0169). MakeAvailable would add qttasktree as a subdirectory.
    FetchContent_Populate(
      qttasktree
      GIT_REPOSITORY https://github.com/qt/qttasktree.git
      GIT_TAG v6.12.1
      SOURCE_DIR "${PROJECT_SOURCE_DIR}/third_party/qttasktree"
    )
  endif()
endif()

find_package(QtCreator REQUIRED COMPONENTS Core ProjectExplorer)

option(WITH_TESTS "Builds with tests" NO)

if(WITH_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  set(IMPLICIT_DEPENDS Qt::Test)
  enable_testing()
endif()

add_subdirectory(src)

if(WITH_TESTS)
  add_subdirectory(tests)
endif()

if(ARGPRESETS_TASKTREE_COMPAT)
  target_include_directories(ArgPresets PRIVATE
    "${PROJECT_SOURCE_DIR}/third_party/qt-tasktree-compat")
endif()

get_target_property(QtCreatorCorePath QtCreator::Core IMPORTED_IMPLIB)
if(NOT QtCreatorCorePath)
  get_target_property(QtCreatorCorePath QtCreator::Core IMPORTED_LOCATION)
endif()
if(NOT QtCreatorCorePath)
  get_target_property(QtCreatorCorePath QtCreator::Core LOCATION)
endif()

# Locator matchers construct QtTaskTree::QSyncTask; the kit often has no TaskTree
# import lib, but Creator ships Qt6TaskTree.dll next to qtcreator.exe.
if(ARGPRESETS_TASKTREE_COMPAT AND WIN32)
  set(_tt_dll "")
  if(QtCreator_DIR)
    get_filename_component(_tt_dll "${QtCreator_DIR}/../../../bin/Qt6TaskTree.dll" ABSOLUTE)
  endif()
  if(NOT EXISTS "${_tt_dll}" AND QtCreatorCorePath)
    get_filename_component(_tt_dll "${QtCreatorCorePath}/../../../bin/Qt6TaskTree.dll" ABSOLUTE)
  endif()
  if(EXISTS "${_tt_dll}")
    set(_tt_machine x64)
    set(_tt_arch "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}")
    if(NOT _tt_arch)
      set(_tt_arch "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    string(TOLOWER "${_tt_arch}" _tt_arch)
    if(_tt_arch MATCHES "arm64|aarch64")
      set(_tt_machine arm64)
    endif()

    set(_tt_implib "${CMAKE_BINARY_DIR}/Qt6TaskTree.lib")
    add_custom_command(
      OUTPUT "${_tt_implib}"
      COMMAND powershell -NoProfile -ExecutionPolicy Bypass
              -File "${PROJECT_SOURCE_DIR}/qmake/generate_qt6tasktree_implib.ps1"
              -Dll "${_tt_dll}" -OutLib "${_tt_implib}" -Machine ${_tt_machine}
      DEPENDS "${_tt_dll}"
              "${PROJECT_SOURCE_DIR}/qmake/generate_qt6tasktree_implib.ps1"
      COMMENT "Generating Qt6TaskTree import library"
      VERBATIM
    )
    add_custom_target(Qt6TaskTreeImplib DEPENDS "${_tt_implib}")
    add_dependencies(ArgPresets Qt6TaskTreeImplib)
    target_link_libraries(ArgPresets PRIVATE "${_tt_implib}")
  endif()
endif()

# No import-lib step outside Windows. Headers alone do not satisfy the link.
if(ARGPRESETS_TASKTREE_COMPAT AND NOT WIN32)
  set(_tt_type "")
  if(TARGET Qt6::TaskTree)
    get_target_property(_tt_type Qt6::TaskTree TYPE)
  endif()
  if(NOT _tt_type OR _tt_type STREQUAL "INTERFACE_LIBRARY")
    message(WARNING
      "ArgPresets is using TaskTree compatibility headers, but no Qt6 TaskTree library is available to link. "
      "Linking may fail with unresolved QtTaskTree symbols. "
      "Install the Qt TaskTree module (Qt 6.11 or newer), or point CMAKE_PREFIX_PATH at a Qt prefix that provides Qt6TaskTree.")
  endif()
endif()

find_program(QtCreatorExecutable
  NAMES
    qtcreator
    qtcreator.exe
    "Qt Creator"
  PATHS
    "${QtCreatorCorePath}/../../../bin"
    "${QtCreatorCorePath}/../../../MacOS"
  NO_DEFAULT_PATH
)
if (QtCreatorExecutable)
  add_custom_target(RunQtCreator
    COMMAND ${QtCreatorExecutable} -pluginpath $<TARGET_FILE_DIR:ArgPresets>
    DEPENDS ArgPresets
  )
  set_target_properties(RunQtCreator PROPERTIES FOLDER "qtc_runnable")
endif()
