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
