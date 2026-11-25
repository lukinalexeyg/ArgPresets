# Standalone Qt Test executable: TemplateEngine, JSON persist helpers, selectionIdFor.
# Does not load the plugin or start Qt Creator.
# PresetStore::mergeImportedPresets is not unit-tested here (needs ProjectExplorer);
# presetsPreparedForImport covers the unique-name + new-id merge it uses.
add_qtc_test(tst_argpresets
  SOURCES
    tst_argpresets.cpp
    ${PROJECT_SOURCE_DIR}/src/preset.h
    ${PROJECT_SOURCE_DIR}/src/presetpersist.cpp
    ${PROJECT_SOURCE_DIR}/src/presetpersist.h
    ${PROJECT_SOURCE_DIR}/src/templateengine.cpp
    ${PROJECT_SOURCE_DIR}/src/templateengine.h
  INCLUDES
    ${PROJECT_SOURCE_DIR}/src
  DEPENDS
    Qt::Core
)
