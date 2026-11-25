# Resolves QTC_INSTALL and sets INCLUDEPATH/LIBS for a standalone qmake plugin
# build. There is no qtcreatorplugin.pri in Qt Creator 7+.

isEmpty(QTC_INSTALL) {
    exists($$PWD/qtcreator.local.pri): include($$PWD/qtcreator.local.pri)
}

isEmpty(QTC_INSTALL): QTC_INSTALL = $$(QTC_INSTALL)

isEmpty(QTC_INSTALL) {
    exists(C:/Qt/Tools/QtCreator/lib/cmake/QtCreator/QtCreatorConfig.cmake) {
        QTC_INSTALL = C:/Qt/Tools/QtCreator
    }
}

isEmpty(QTC_INSTALL) {
    error("Set QTC_INSTALL to the Qt Creator Plugin Development install \
(for example C:/Qt/Tools/QtCreator). Copy qmake/qtcreator.local.pri.example \
to qmake/qtcreator.local.pri, or set the QTC_INSTALL environment variable.")
}

QTC_INSTALL ~= s,\\\\,/,g

QTC_SRC_INCLUDE = $$QTC_INSTALL/include/qtcreator/src
INCLUDEPATH += $$quote($$QTC_SRC_INCLUDE)
INCLUDEPATH += $$quote($$QTC_SRC_INCLUDE/libs)
INCLUDEPATH += $$quote($$QTC_SRC_INCLUDE/plugins)

LIBS += -L$$quote($$QTC_INSTALL/bin) -lUtils -lExtensionSystem -lAggregation
LIBS += -L$$quote($$QTC_INSTALL/lib/qtcreator/plugins) -lCore -lProjectExplorer
