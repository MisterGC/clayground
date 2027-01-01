# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Clay Network Plugin - P2P networking for games, apps, and distributed systems
# Uses WebRTC for all platforms:
#   WASM: WebRTC via browser APIs + PeerJS signaling
#   Desktop/Mobile: WebRTC via libdatachannel + PeerJS signaling (cloud) or local signaling (LAN)
#
include(clayplugin)
include(claybuildcache)

# Common sources (all platforms)
set(COMMON_SOURCES
    claywebaccess.cpp
    claywebaccess.h
    link_conditioner.cpp
    link_conditioner.h
    sender.h
    handshake.h
    hostloss.h
    attempt.h
    plainvalue.h
    statebatch.h
    replica.h
    resume.h
    sessionclock.h
    testhooks.h
)

set(COMMON_QML
    Network.qml
    ClayHttpClient.qml
    StateInterpolator.qml
    NetworkMonitor.qml
    ReplicatedObject.qml
    Replicas.qml
)

if(EMSCRIPTEN)
    # WASM: WebRTC via browser + PeerJS signaling
    set(PLATFORM_SOURCES
        claynetwork_wasm.cpp
        claynetwork_wasm.h
    )

    # The browser's link conditioner and its count of messages (#325) are
    # plain JS, so node can test them (tests/*.test.js); the backend embeds
    # each as a string and evaluates it in the page. COPYONLY rewrites the
    # header only when the script changed, so an unrelated reconfigure
    # rebuilds nothing.
    function(_clay_network_embed_js name constant)
        file(READ ${CMAKE_CURRENT_SOURCE_DIR}/${name}.js _js)
        file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/${name}_js.h.tmp
            "// Generated from ${name}.js - do not edit\n"
            "#pragma once\n"
            "static const char ${constant}[] = R\"CLAYJS(${_js})CLAYJS\";\n")
        configure_file(${CMAKE_CURRENT_BINARY_DIR}/${name}_js.h.tmp
                       ${CMAKE_CURRENT_BINARY_DIR}/${name}_js.h COPYONLY)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                     ${CMAKE_CURRENT_SOURCE_DIR}/${name}.js)
    endfunction()
    _clay_network_embed_js(link_conditioner kLinkConditionerJs)
    _clay_network_embed_js(delivery kDeliveryJs)
else()
    # Native: WebRTC via libdatachannel
    # Disable unneeded features
    set(NO_MEDIA ON CACHE BOOL "" FORCE)
    set(NO_WEBSOCKET OFF CACHE BOOL "" FORCE)  # We need WebSocket for signaling
    set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
    set(NO_TESTS ON CACHE BOOL "" FORCE)

    # Android has no OpenSSL to link, so libdatachannel gets Mbed TLS there
    # (#702). Every other platform keeps OpenSSL; switched on for a desktop
    # build, the network tests check the library the Quest apps carry.
    if(ANDROID)
        set(_clay_network_mbedtls ON)
    else()
        set(_clay_network_mbedtls OFF)
    endif()
    option(CLAY_NETWORK_MBEDTLS "Clayground.Network uses Mbed TLS instead of OpenSSL"
           ${_clay_network_mbedtls})
    if(CLAY_NETWORK_MBEDTLS)
        include(${CMAKE_CURRENT_SOURCE_DIR}/mbedtls.cmake)
        set(USE_MBEDTLS ON CACHE BOOL "" FORCE)
    else()
        set(USE_MBEDTLS OFF CACHE BOOL "" FORCE)
    endif()

    clay_fetch(libdatachannel
        GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel
        GIT_TAG v0.21.2
        GIT_SHALLOW TRUE
        # A WebSocket opened right after another one closed could fail with
        # "TCP connection failed": its fd got the closed socket's poll
        # events (#348). Not fixed upstream as of v0.24.6.
        PATCH_COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-pollservice-fd-reuse.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        # On Windows a socket closed at the wrong moment ended the thread that
        # serves all connections (#421). Fixed in libdatachannel 0.22, taken
        # over from there.
        COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-pollservice-wsaenotsock.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        # The bundled plog and usrsctp ask for CMake 3.0, which CMake 4
        # refuses; a game that adds Clayground as a subdirectory had to pass
        # -DCMAKE_POLICY_VERSION_MINIMUM=3.5 itself (#334). 3.5 is what that
        # flag gave them, so their policies stay as they were.
        COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-cmake-minimum.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        # On Windows a WebSocket client did not check the server's certificate
        # whatever it was told; now Windows judges it (#344). Not fixed
        # upstream as of v0.25.0.
        COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-windows-verify.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        # A server certificate that was refused read "TLS connection failed", as
        # any other failure; now the error says why (#860)
        COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-certificate-reason.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        # With Mbed TLS, as on Android, a signaling server that said nothing
        # for 10 s was never heard again, and the next message to it froze the
        # app (#869). Fixed in libdatachannel 0.24.3 and 0.25.0, taken over
        # from there.
        COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-mbedtls-idle.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        # Somebody behind a mobile network did not get through a relay server
        # that only the other one has (#797). Fixed in libjuice 1.6.0, taken
        # over from there.
        COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libjuice-relayed-reflexive.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        # Whoever was reached before the other one's answer was there named the
        # wrong end of the connection, and a relay server as a direct way (#797).
        # Fixed in libjuice 1.7.5, taken over from there.
        COMMAND ${CMAKE_COMMAND}
            -DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/patches/libjuice-early-reflexive.patch
            -P ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
        CACHE_KEY_FILES ${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-pollservice-fd-reuse.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-pollservice-wsaenotsock.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-cmake-minimum.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-windows-verify.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-certificate-reason.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/libdatachannel-mbedtls-idle.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/libjuice-relayed-reflexive.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/libjuice-early-reflexive.patch
                        ${CMAKE_CURRENT_SOURCE_DIR}/patches/apply_patch.cmake
    )

    # The libraries of its own are linked in with it
    set_property(GLOBAL APPEND PROPERTY CLAY_LICENSE_TEXTS
        "libdatachannel|${libdatachannel_SOURCE_DIR}/LICENSE"
        "libjuice|${libdatachannel_SOURCE_DIR}/deps/libjuice/LICENSE"
        "usrsctp|${libdatachannel_SOURCE_DIR}/deps/usrsctp/LICENSE.md"
        "plog|${libdatachannel_SOURCE_DIR}/deps/plog/LICENSE")

    set(PLATFORM_SOURCES
        claynetwork_native.cpp
        claynetwork_native.h
        signaling_peerjs.cpp
        signaling_peerjs.h
        signaling_local.cpp
        signaling_local.h
        cacertificates.h
        lanaddress.h
        librarylog.h
        trysend.h
        lanrooms.cpp
        lanrooms.h
    )
endif()

set(LINK_LIBRARIES
    Qt::Core
    Qt::Quick
    Qt::Qml
    Qt::Network
)

if(ANDROID)
    # Static like the plugins there: a shared one would have to be named to
    # Qt's packaging tool by hand
    list(APPEND LINK_LIBRARIES LibDataChannel::LibDataChannelStatic)
elseif(NOT EMSCRIPTEN)
    list(APPEND LINK_LIBRARIES LibDataChannel::LibDataChannel)
endif()

clay_plugin(Network
    VERSION 2.0

    SOURCES
        ${COMMON_SOURCES}
        ${PLATFORM_SOURCES}

    QML_FILES
        ${COMMON_QML}

    LINK_LIBS
        ${LINK_LIBRARIES}
)

if(EMSCRIPTEN)
    target_include_directories(ClayNetwork PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
elseif(CLAY_NETWORK_MBEDTLS)
    target_compile_definitions(ClayNetwork PRIVATE CLAY_NETWORK_MBEDTLS)
endif()

# StateInterpolator against a stub network (#304). It imports the QML
# sources by directory and needs no C++ type, so it runs on Windows too.
include(claytest)
clay_add_qml_test(network_qml DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml)

# Add tests (only for native builds, not WASM). The top level calls
# enable_testing() but not include(CTest), so BUILD_TESTING is undefined
# unless somebody sets it - CI does not, and gated on it alone the net gym
# never ran there. Default it to on, like tools/common does.
if(NOT (EMSCRIPTEN OR ANDROID) AND (NOT DEFINED BUILD_TESTING OR BUILD_TESTING))
    add_subdirectory(tests)
endif()
