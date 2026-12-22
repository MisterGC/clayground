# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# The TLS library under libdatachannel where the system brings no OpenSSL to
# link: Android (#702). Built from the project's own release, pinned by its
# checksum, and linked statically into the app. 3.6 is the long-term branch;
# libdatachannel 0.21 does not know the 4.x one.
#
# Licence: Apache-2.0 or GPL-2.0-or-later, taken here as Apache-2.0.

include(claybuildcache)

set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(MBEDTLS_USER_CONFIG_FILE "${CMAKE_CURRENT_LIST_DIR}/mbedtls_config.h" CACHE FILEPATH "" FORCE)

clay_fetch(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2
    URL_HASH SHA256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
)

set_property(GLOBAL APPEND PROPERTY CLAY_LICENSE_TEXTS "mbedtls|${mbedtls_SOURCE_DIR}/LICENSE")

# They end up inside a shared library, on every platform
set_target_properties(mbedtls mbedx509 mbedcrypto everest p256m
    PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The one target libdatachannel asks for. Imported, so that it stays out of
# the export set libdatachannel writes for an install nobody does.
if(NOT TARGET MbedTLS::MbedTLS)
    add_library(MbedTLS::MbedTLS INTERFACE IMPORTED GLOBAL)
    target_link_libraries(MbedTLS::MbedTLS INTERFACE
        MbedTLS::mbedtls MbedTLS::mbedx509 MbedTLS::mbedcrypto)
endif()
