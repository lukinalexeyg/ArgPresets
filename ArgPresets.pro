TEMPLATE = lib
TARGET = ArgPresets
CONFIG += plugin c++20
QT += widgets

include(qmake/qtcreator_paths.pri)

# Match official Qt Creator 21.0.0 plugin metadata.
IDE_VERSION = 21.0.0
IDE_VERSION_COMPAT = 21.0.0

DEFINES += QT_CREATOR
DEFINES += QT_NO_CAST_TO_ASCII QT_RESTRICTED_CAST_FROM_ASCII
DEFINES += QT_NO_FOREACH QT_NO_JAVA_STYLE_ITERATORS QT_USE_QSTRINGBUILDER
DEFINES += UNICODE _UNICODE

INCLUDEPATH += $$PWD/src
INCLUDEPATH += $$OUT_PWD
INCLUDEPATH += $$PWD/third_party/qt-tasktree-compat
DEPENDPATH += $$OUT_PWD

!exists($$PWD/third_party/qttasktree/src/tasktree/qtasktree.h) {
    error("Missing third_party/qttasktree. Configure CMake once to fetch it, or run: git clone --depth 1 --branch v6.12.1 https://github.com/qt/qttasktree.git third_party/qttasktree")
}

SOURCES += \
    src/argpresetsplugin.cpp \
    src/argpresetsactions.cpp \
    src/argpresetsaspect.cpp \
    src/argpresetsdialogs.cpp \
    src/argpresetslocatorfilter.cpp \
    src/presetcontroller.cpp \
    src/presetpersist.cpp \
    src/presetstore.cpp \
    src/templateengine.cpp \
    src/templateflowdialog.cpp \
    src/targetselectorlayout.cpp \
    src/targetselectorpresets.cpp

HEADERS += \
    src/argpresetsplugin.h \
    src/argpresetsactions.h \
    src/argpresetsaspect.h \
    src/argpresetsconstants.h \
    src/argpresetsdialogs.h \
    src/argpresetslocatorfilter.h \
    src/preset.h \
    src/presetcontroller.h \
    src/presetpersist.h \
    src/presetstore.h \
    src/templateengine.h \
    src/templateflowdialog.h \
    src/targetselectorlayout.h \
    src/targetselectorpresets.h

DESTDIR = $$OUT_PWD

# QMAKE_SUBSTITUTES: src/ArgPresets.json.qmake.in uses !!IDE_VERSION!! / !!IDE_VERSION_COMPAT!!.
# A raw QMAKE_SUBSTITUTES entry would keep the extra ".qmake" suffix, so the extra
# compiler writes $$OUT_PWD/ArgPresets.json for Q_PLUGIN_METADATA.
ARGPRESETS_JSON_IN = $$PWD/src/ArgPresets.json.qmake.in
json_sub.input = ARGPRESETS_JSON_IN
json_sub.output = $$OUT_PWD/ArgPresets.json
json_sub.CONFIG += no_link target_predeps
json_sub.commands = powershell -NoProfile -ExecutionPolicy Bypass -File $$shell_quote($$shell_path($$PWD/qmake/generate_argpresets_json.ps1)) -InFile \"${QMAKE_FILE_IN}\" -OutFile \"${QMAKE_FILE_OUT}\" -Version $$IDE_VERSION -Compat $$IDE_VERSION_COMPAT
QMAKE_EXTRA_COMPILERS += json_sub

win32 {
    CONFIG += skip_target_version_ext
    CONFIG += unversioned_libname

    # Locator matchers need Qt6TaskTree.dll (shipped with Creator; kit often has no .lib).
    TASKTREE_DLL = $$QTC_INSTALL/bin/Qt6TaskTree.dll
    TASKTREE_IMPLIB = $$OUT_PWD/Qt6TaskTree.lib
    exists($$TASKTREE_DLL) {
        tasktree_implib.input = TASKTREE_DLL
        tasktree_implib.output = $$TASKTREE_IMPLIB
        tasktree_implib.CONFIG += no_link target_predeps
        tasktree_implib.commands = powershell -NoProfile -ExecutionPolicy Bypass -File $$shell_quote($$shell_path($$PWD/qmake/generate_qt6tasktree_implib.ps1)) -Dll \"${QMAKE_FILE_IN}\" -OutLib \"${QMAKE_FILE_OUT}\"
        QMAKE_EXTRA_COMPILERS += tasktree_implib
        LIBS += $$quote($$shell_path($$TASKTREE_IMPLIB))
    }
}
