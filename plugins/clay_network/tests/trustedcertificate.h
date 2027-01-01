// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

// A certificate this machine trusts as a root for as long as the object lives.
//
// Elsewhere than on Windows that is a file SSL_CERT_FILE names, which OpenSSL
// and, for Mbed TLS, cacertificates.h read. Windows has one place for it, the
// certificate store of the machine (#344): the user's own store asks in a
// dialog. That changes the computer the test runs on and takes an
// administrator, so it happens only with CLAY_TEST_MACHINE_CERT_STORE=1, which
// CI sets. The key of such a certificate never leaves the test's memory.

#include <QString>

#include <memory>
#include <string>

class TrustedCertificate
{
public:
    explicit TrustedCertificate(const std::string &pem);
    ~TrustedCertificate();

    // Whether this run may make a certificate trusted at all
    static bool allowed();

    // Empty once the certificate is trusted, otherwise why it is not
    QString error() const;

private:
    struct Private;
    std::unique_ptr<Private> d;
};
