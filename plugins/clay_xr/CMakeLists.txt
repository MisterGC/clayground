# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clayground.Xr: a 3D scene in a VR headset (#672).
#
# The one module that imports Qt's VR module, Qt Quick 3D Xr, which is a
# preview in Qt and not in every kit. plugins/CMakeLists.txt adds this
# directory only when the module is there; nothing else may depend on it.

include(clayplugin)

clay_plugin(Xr
    VERSION 1.0
    SOURCES
        keepawake.cpp
        keepawake.h
    QML_FILES
        ComfortPanel.qml
        ComfortSettings.qml
        XrScene.qml
        XrSticks.qml
    LINK_LIBS
        Qt::Core
        Qt::Qml
        Qt::Quick
        Qt::Quick3D
        Qt::Quick3DXr
)

if(APPLE AND NOT IOS)
    target_link_libraries(ClayXr PRIVATE "-framework CoreFoundation" "-framework Foundation" objc)
endif()

# The stick logic by itself, and the host without a headset. The runtime named
# here does not exist, so the suite never opens a session in a simulator or a
# headset that happens to be on.
include(claytest)
clay_add_qml_test(xr_qml IMPORTS_BUILT_MODULE
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests)
set_property(TEST qml_xr_qml APPEND PROPERTY ENVIRONMENT
    "XR_RUNTIME_JSON=${CMAKE_CURRENT_BINARY_DIR}/no-runtime.json")
