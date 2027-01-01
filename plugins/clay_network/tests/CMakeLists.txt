# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Unit tests for clay_network plugin

find_package(Qt6 REQUIRED COMPONENTS Test)
include(claytest)

# Serialization tests (no network required)
add_executable(tst_network_serialization
    tst_network_serialization.cpp
)

set_target_properties(tst_network_serialization PROPERTIES AUTOMOC ON)

# sender.h - the sender attribution both backends share
target_include_directories(tst_network_serialization PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_network_serialization PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME network_serialization COMMAND tst_network_serialization)
set_tests_properties(network_serialization PROPERTIES LABELS "network;unit")

# Link conditioner (#301): what loss, latency, jitter, a bandwidth cap and a
# blackout do to a packet, on a test clock. Qt Core only.
add_executable(tst_link_conditioner
    tst_link_conditioner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../link_conditioner.cpp
)

set_target_properties(tst_link_conditioner PROPERTIES AUTOMOC ON)

target_include_directories(tst_link_conditioner PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_link_conditioner PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME network_link_conditioner COMMAND tst_link_conditioner)
set_tests_properties(network_link_conditioner PROPERTIES LABELS "network;unit")

# The browser's twin of it, link_conditioner.js, against the same cases
clay_add_node_test(network_link_conditioner
    SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/link_conditioner.test.js)

# Coming back after a dropout (#325): the count of the reliable messages and
# the proof of whose place it is. Header only, Qt Core.
add_executable(tst_resume
    tst_resume.cpp
)

set_target_properties(tst_resume PROPERTIES AUTOMOC ON)

target_include_directories(tst_resume PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_resume PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME network_resume COMMAND tst_resume)
set_tests_properties(network_resume PROPERTIES LABELS "network;unit")

# The browser's twin of the count, delivery.js, against the same cases
clay_add_node_test(network_delivery
    SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/delivery.test.js)

# Session clock (#304): a joiner's offset to the host from ping round
# trips, how close two joiners get under jitter, the per-sender transit.
# Header only, Qt Core.
add_executable(tst_session_clock
    tst_session_clock.cpp
)

set_target_properties(tst_session_clock PROPERTIES AUTOMOC ON)

target_include_directories(tst_session_clock PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_session_clock PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME network_session_clock COMMAND tst_session_clock)
set_tests_properties(network_session_clock PROPERTIES LABELS "network;unit")

# Replicated objects (#306): the object table every node keeps, three of
# them wired like a Star network in memory. Header only, Qt Core.
add_executable(tst_replica
    tst_replica.cpp
)

set_target_properties(tst_replica PROPERTIES AUTOMOC ON)

target_include_directories(tst_replica PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_replica PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME network_replica COMMAND tst_replica)
set_tests_properties(network_replica PROPERTIES LABELS "network;unit")

# The certificates a device trusts (#702), out of a folder as Android has it.
# Header only, Qt Core.
add_executable(tst_ca_certificates
    tst_ca_certificates.cpp
)

set_target_properties(tst_ca_certificates PROPERTIES AUTOMOC ON)

target_include_directories(tst_ca_certificates PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_ca_certificates PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME network_ca_certificates COMMAND tst_ca_certificates)
set_tests_properties(network_ca_certificates PROPERTIES LABELS "network;unit")

# HTTP auth tests - drive ClayHttpClient against a local echo server and assert
# the headers that actually go out. ClayWebAccess is compiled in and registered
# by hand and the QML file is loaded from the source tree, so this needs
# neither the built plugin nor a QML import path (#85).
find_package(Qt6 REQUIRED COMPONENTS Gui Network Qml Quick)

add_executable(tst_http_auth
    tst_http_auth.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../claywebaccess.cpp
)

set_target_properties(tst_http_auth PROPERTIES AUTOMOC ON)

target_include_directories(tst_http_auth PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_compile_definitions(tst_http_auth PRIVATE
    CLAY_HTTP_CLIENT_QML="${CMAKE_CURRENT_SOURCE_DIR}/../ClayHttpClient.qml"
)

target_link_libraries(tst_http_auth PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::Test
)

add_test(NAME network_http_auth COMMAND tst_http_auth)
set_tests_properties(network_http_auth PROPERTIES
    LABELS "network;unit"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

# Net Gym - multi-instance state-sync integration test driven through the
# inspector protocol (needs the loader binary and Python). The loader target
# is defined after the plugins dir, so gate on the tools condition - the
# $<TARGET_FILE:...> genex resolves at generate time when it exists.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND CLAYGROUND_WITH_TOOLS AND NOT (ANDROID OR IOS OR EMSCRIPTEN))
    add_test(NAME network_sync_gym
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gym/run_net_gym.py
                --loader $<TARGET_FILE:clayliveloader>
    )
    set_tests_properties(network_sync_gym PROPERTIES
        LABELS "network;integration;gym"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_NET_GYM_LOG_ROOT=${CMAKE_BINARY_DIR}/net-gym-logs"
        TIMEOUT 300
        # four loader instances: four of ctest's parallel slots (#384)
        PROCESSORS 4
    )

    # The same gym over Cloud signaling, through clay-dev-server's PeerJS
    # relay from this checkout (#301). The relay needs wsproto; without it
    # the test is not registered, and configure says so.
    execute_process(COMMAND ${Python3_EXECUTABLE} -c "import wsproto"
                    RESULT_VARIABLE _clay_has_wsproto OUTPUT_QUIET ERROR_QUIET)
    if(_clay_has_wsproto EQUAL 0)
        add_test(NAME network_sync_gym_cloud
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gym/run_net_gym.py
                    --loader $<TARGET_FILE:clayliveloader> --signaling cloud
        )
        set_tests_properties(network_sync_gym_cloud PROPERTIES
            LABELS "network;integration;gym"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CLAY_NET_GYM_LOG_ROOT=${CMAKE_BINARY_DIR}/net-gym-logs"
            TIMEOUT 300
            # four loader instances: four of ctest's parallel slots (#384)
            PROCESSORS 4
        )
    else()
        message(STATUS "wsproto not found for ${Python3_EXECUTABLE} - "
                       "network_sync_gym_cloud is not registered (pip install wsproto)")
    endif()
endif()

# Native Cloud signaling against an in-process PeerJS server: certificate
# check and its opt-out, the heartbeat that keeps a host joinable past the
# server's idle timeout, a dropped connection as signalingLost (#320). The
# backend is compiled in, so neither the plugin nor a QML engine is needed.
# The hold takes the full 120 s the issue asks for; CLAY_NET_HOLD_MS shortens
# it for a quick local run. On Windows the tests with a certificate the machine
# trusts need CLAY_TEST_MACHINE_CERT_STORE=1 (trustedcertificate.h).
find_package(OpenSSL REQUIRED)

add_executable(tst_cloud_signaling
    tst_cloud_signaling.cpp
    testcertificate.h
    trustedcertificate.cpp
    trustedcertificate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../claynetwork_native.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../link_conditioner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_peerjs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_local.cpp
)

set_target_properties(tst_cloud_signaling PROPERTIES AUTOMOC ON)

target_include_directories(tst_cloud_signaling PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_cloud_signaling PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::Test
    LibDataChannel::LibDataChannel
    OpenSSL::SSL
    OpenSSL::Crypto
)
if(WIN32)
    target_link_libraries(tst_cloud_signaling PRIVATE crypt32)
    target_sources(tst_cloud_signaling PRIVATE failingwindowscall.cpp failingwindowscall.h)
    target_compile_definitions(tst_cloud_signaling PRIVATE
        CLAY_DATACHANNEL_DLL="$<TARGET_FILE_NAME:LibDataChannel::LibDataChannel>")
endif()

if(CLAY_NETWORK_MBEDTLS)
    target_compile_definitions(tst_cloud_signaling PRIVATE CLAY_NETWORK_MBEDTLS)
endif()

add_test(NAME network_cloud_signaling COMMAND tst_cloud_signaling)
set_tests_properties(network_cloud_signaling PROPERTIES
    LABELS "network;integration"
    TIMEOUT 300
)

# What a signaling server sends in one go, in every way TLS and TCP can cut it,
# also after a silence (#869): against OpenSSL here, and against Mbed TLS with
# -DCLAY_NETWORK_MBEDTLS=ON. A joiner that hangs ends it after 60 s.
add_executable(tst_signaling_burst
    tst_signaling_burst.cpp
    testcertificate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_peerjs.cpp
)

set_target_properties(tst_signaling_burst PROPERTIES AUTOMOC ON)

target_include_directories(tst_signaling_burst PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_signaling_burst PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Test
    LibDataChannel::LibDataChannel
    OpenSSL::SSL
    OpenSSL::Crypto
)

if(CLAY_NETWORK_MBEDTLS)
    target_compile_definitions(tst_signaling_burst PRIVATE CLAY_NETWORK_MBEDTLS)
endif()

add_test(NAME network_signaling_burst COMMAND tst_signaling_burst)
set_tests_properties(network_signaling_burst PROPERTIES
    LABELS "network;integration"
    TIMEOUT 120
)

# LAN signaling (#321): a taken id is refused, closed sockets are dropped
# after connect/close cycles, a malformed LAN code fails before it connects.
# Same compiled-in backend as tst_cloud_signaling.
add_executable(tst_local_signaling
    tst_local_signaling.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../claynetwork_native.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../link_conditioner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_peerjs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_local.cpp
)

set_target_properties(tst_local_signaling PROPERTIES AUTOMOC ON)

target_include_directories(tst_local_signaling PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_local_signaling PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::Test
    LibDataChannel::LibDataChannel
)

add_test(NAME network_local_signaling COMMAND tst_local_signaling)
set_tests_properties(network_local_signaling PROPERTIES
    LABELS "network;integration"
    TIMEOUT 120
)

# Finding a network on the local network (#702): who answers, with what, and
# what a stranger's answer can put into the list
add_executable(tst_lan_rooms
    tst_lan_rooms.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../lanrooms.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../lanrooms.h
)

set_target_properties(tst_lan_rooms PROPERTIES AUTOMOC ON)

target_include_directories(tst_lan_rooms PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_lan_rooms PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::Test
)

add_test(NAME network_lan_rooms COMMAND tst_lan_rooms)
set_tests_properties(network_lan_rooms PROPERTIES
    LABELS "network;integration"
    TIMEOUT 60
)

# Leaving (#299): a goodbye reaches the other side at once, a silent host is
# dropped from missing pongs within the grace period plus a ping interval, a
# link out for less than the grace period loses nobody. Two backends in one
# process over Local signaling.
add_executable(tst_peer_liveness
    tst_peer_liveness.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../claynetwork_native.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../link_conditioner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_peerjs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_local.cpp
)

set_target_properties(tst_peer_liveness PROPERTIES AUTOMOC ON)

target_include_directories(tst_peer_liveness PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_peer_liveness PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::Test
    LibDataChannel::LibDataChannel
)

add_test(NAME network_peer_liveness COMMAND tst_peer_liveness)
set_tests_properties(network_peer_liveness PROPERTIES
    LABELS "network;integration"
    TIMEOUT 120
)

# Coming back (#325): a joiner whose connection drops is away and then the node
# it was, with its objects and all messages; after the hold time it has left.
# Up to four backends in one process over Local signaling.
add_executable(tst_comeback
    tst_comeback.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../claynetwork_native.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../link_conditioner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_peerjs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_local.cpp
)

set_target_properties(tst_comeback PROPERTIES AUTOMOC ON)

target_include_directories(tst_comeback PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(tst_comeback PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::Test
    LibDataChannel::LibDataChannel
)

# Three beside each other, as each waits for real seconds: the way back, what
# was missed meanwhile, and who has no place or not that one
add_test(NAME network_comeback COMMAND tst_comeback -maxwarnings 0
    aDropoutWithTheDefaults itComesBackAsItself theHostNoticesFirst theHostDropsOut itDropsOutAgain
    aFullNetworkTakesItBack anotherVersionIsRefused)
add_test(NAME network_comeback_missed COMMAND tst_comeback -maxwarnings 0
    nothingReliableIsLostOrComesTwice itsObjectsStay whatHappenedToObjectsMeanwhile theNewestStateIsSentAgain
    whoeverJoinsMeanwhileHearsWhoIsAway theProgramOfTheHostHasEnded aGoodbyeIsForGood
    whoHasMissedTooMuchHasLeft)
add_test(NAME network_comeback_place COMMAND tst_comeback -maxwarnings 0
    afterTheHoldTimeItHasLeft aJoinerGivesUpAfterTheHoldTime withoutAHoldTimeItLeavesAtOnce
    whoeverIsPutOutDoesNotComeBack somebodyHeldApartHasNoPlace itsPlaceIsNobodyElses nobodyElseTakesThePlace
    theSameClientTokenIsNotEnough itLeavesWhileItIsAway nobodyIsCalledLikeATry)
set_tests_properties(network_comeback network_comeback_missed network_comeback_place PROPERTIES
    LABELS "network;integration"
    TIMEOUT 180
)

# A close that libdatachannel reports after its object is gone (#357, #359):
# the test hook holds the close callback while the test destroys the object.
# The hook is compiled into this target only.
add_executable(tst_late_close
    tst_late_close.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../claynetwork_native.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../link_conditioner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_peerjs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_local.cpp
)

set_target_properties(tst_late_close PROPERTIES AUTOMOC ON)

target_include_directories(tst_late_close PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_compile_definitions(tst_late_close PRIVATE CLAY_NETWORK_TEST_HOOKS)

target_link_libraries(tst_late_close PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::Test
    LibDataChannel::LibDataChannel
)

add_test(NAME network_late_close COMMAND tst_late_close)
set_tests_properties(network_late_close PROPERTIES
    LABELS "network;integration"
    TIMEOUT 120
)

# Replicated objects (#306) between a host and two joiners in one process
# over Local signaling. With the object-operation test hook, so a test can
# make the host drop a spawn.
add_executable(tst_replicated_objects
    tst_replicated_objects.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../claynetwork_native.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../link_conditioner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_peerjs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../signaling_local.cpp
)

set_target_properties(tst_replicated_objects PROPERTIES AUTOMOC ON)

target_include_directories(tst_replicated_objects PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_compile_definitions(tst_replicated_objects PRIVATE CLAY_NETWORK_TEST_HOOKS)

target_link_libraries(tst_replicated_objects PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::Test
    LibDataChannel::LibDataChannel
)

add_test(NAME network_replicated_objects COMMAND tst_replicated_objects)
set_tests_properties(network_replicated_objects PROPERTIES
    LABELS "network;integration"
    TIMEOUT 180
)

# libdatachannel's poll thread goes on when its sockets are closed (#421).
# The library does not export its internals on Windows, so the patched
# sources are compiled in.
add_executable(tst_poll_service
    tst_poll_service.cpp
    ${libdatachannel_SOURCE_DIR}/src/impl/pollservice.cpp
    ${libdatachannel_SOURCE_DIR}/src/impl/pollinterrupter.cpp
    ${libdatachannel_SOURCE_DIR}/src/impl/utils.cpp
)

set_target_properties(tst_poll_service PROPERTIES AUTOMOC ON)

target_include_directories(tst_poll_service PRIVATE
    ${libdatachannel_SOURCE_DIR}/include
    ${libdatachannel_SOURCE_DIR}/include/rtc
    ${libdatachannel_SOURCE_DIR}/src
)

target_compile_definitions(tst_poll_service PRIVATE RTC_STATIC)
if(WIN32)
    target_compile_definitions(tst_poll_service PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(tst_poll_service PRIVATE ws2_32)
endif()

target_link_libraries(tst_poll_service PRIVATE
    Qt6::Core
    Qt6::Test
    plog::plog
)

add_test(NAME network_poll_service COMMAND tst_poll_service)
set_tests_properties(network_poll_service PROPERTIES
    LABELS "network;unit"
    TIMEOUT 60
)
