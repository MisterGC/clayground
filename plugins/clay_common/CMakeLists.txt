include (clayplugin)

# Needs to be told first otherwise clay_p / qml_add_module don't generate
# instructions for singletons
set_source_files_properties(Clayground.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

clay_plugin( Common

    VERSION 1.0

    SOURCES
        clayplatform.cpp
        clayplatform.h
        claystopwatch.cpp
        claystopwatch.h

    QML_FILES Clayground.qml SceneState.qml

    LINK_LIBS
        Qt::Core
        Qt::Quick
        Qt::Qml
)

include(claytest)
# IMPORTS_BUILT_MODULE: SceneState registers with the Clayground singleton,
# whose ClayPlatform is C++, so the suite loads the built module (#192).
clay_add_qml_test(common_qml IMPORTS_BUILT_MODULE
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml)
