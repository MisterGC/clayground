// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Laid over Mbed TLS's default configuration (mbedtls.cmake). libdatachannel
// runs its connections on several threads, and what they share inside Mbed
// TLS - the crypto core each of them initialises - is only guarded with
// these two. They change the layout of its types, so whoever includes its
// headers has to see them too: MBEDTLS_USER_CONFIG_FILE is a public
// definition of its targets.
#pragma once

#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_PTHREAD

// libdatachannel names the types of this extension even when it is built
// without media
#define MBEDTLS_SSL_DTLS_SRTP
