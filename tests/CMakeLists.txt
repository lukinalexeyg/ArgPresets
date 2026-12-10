# Standalone Qt Test executable: TemplateEngine, JSON persist helpers, ProjectPresets,
# TemplateStore and PresetListModel (fake backends, no Qt Creator).
# Does not load the plugin or start Qt Creator.
add_qtc_test(tst_argpresets
  SOURCES
    tst_argpresets.cpp
    ${PROJECT_SOURCE_DIR}/src/argpresetsconstants.h
    ${PROJECT_SOURCE_DIR}/src/argpresetslog.cpp
    ${PROJECT_SOURCE_DIR}/src/argpresetslog.h
    ${PROJECT_SOURCE_DIR}/src/preset.h
    ${PROJECT_SOURCE_DIR}/src/presetlistmodel.cpp
    ${PROJECT_SOURCE_DIR}/src/presetlistmodel.h
    ${PROJECT_SOURCE_DIR}/src/presetpersist.cpp
    ${PROJECT_SOURCE_DIR}/src/presetpersist.h
    ${PROJECT_SOURCE_DIR}/src/presetsbackend.h
    ${PROJECT_SOURCE_DIR}/src/projectpresets.cpp
    ${PROJECT_SOURCE_DIR}/src/projectpresets.h
    ${PROJECT_SOURCE_DIR}/src/templateengine.cpp
    ${PROJECT_SOURCE_DIR}/src/templateengine.h
    ${PROJECT_SOURCE_DIR}/src/templatestore.cpp
    ${PROJECT_SOURCE_DIR}/src/templatestore.h
  INCLUDES
    ${PROJECT_SOURCE_DIR}/src
  DEPENDS
    Qt::Core
)

# Template quoting checked against Qt Creator's own argument splitter
# (Utils::ProcessArgs) for Windows and Unix rules. Links Qt Creator's Utils.
find_package(QtCreator REQUIRED COMPONENTS Utils)
add_qtc_test(tst_argquoting
  SOURCES
    tst_argquoting.cpp
    ${PROJECT_SOURCE_DIR}/src/templateengine.cpp
    ${PROJECT_SOURCE_DIR}/src/templateengine.h
  INCLUDES
    ${PROJECT_SOURCE_DIR}/src
  DEPENDS
    Qt::Core
    QtCreator::Utils
)
if(TARGET tst_argquoting)
  if(ARGPRESETS_TASKTREE_COMPAT)
    target_include_directories(tst_argquoting PRIVATE
      "${PROJECT_SOURCE_DIR}/third_party/qt-tasktree-compat")
  endif()
  if(WIN32)
    # Utils.dll and the Qt Creator DLLs it needs live next to qtcreator.exe.
    set_tests_properties(tst_argquoting PROPERTIES
      ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<SHELL_PATH:$<TARGET_FILE_DIR:QtCreator::Utils>>")
  endif()
endif()
