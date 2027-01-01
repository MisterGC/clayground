// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "trustedcertificate.h"

#ifdef Q_OS_WIN

// A file of its own, as wincrypt.h and OpenSSL's headers share names
#include <windows.h>
#include <wincrypt.h>

struct TrustedCertificate::Private {
    HCERTSTORE store = nullptr;
    PCCERT_CONTEXT cert = nullptr;
    QString error;
};

bool TrustedCertificate::allowed()
{
    return qEnvironmentVariableIntValue("CLAY_TEST_MACHINE_CERT_STORE") == 1;
}

TrustedCertificate::TrustedCertificate(const std::string &pem) : d(std::make_unique<Private>())
{
    BYTE der[8192];
    DWORD size = sizeof(der);
    if (!CryptStringToBinaryA(pem.c_str(), 0, CRYPT_STRING_BASE64HEADER, der, &size, nullptr,
                              nullptr)) {
        d->error = QStringLiteral("not a certificate, error %1").arg(GetLastError());
        return;
    }
    d->store = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0, CERT_SYSTEM_STORE_LOCAL_MACHINE,
                             L"ROOT");
    if (!d->store
        || !CertAddEncodedCertificateToStore(d->store, X509_ASN_ENCODING, der, size,
                                             CERT_STORE_ADD_ALWAYS, &d->cert)) {
        d->error = QStringLiteral("cannot write to the machine's root store, error %1")
                       .arg(GetLastError());
        return;
    }
    CertResyncCertificateChainEngine(nullptr);
}

TrustedCertificate::~TrustedCertificate()
{
    if (d->cert && !CertDeleteCertificateFromStore(d->cert))
        qWarning("The test's certificate is still in the machine's root store, error %lu",
                 GetLastError());
    if (d->store)
        CertCloseStore(d->store, 0);
    CertResyncCertificateChainEngine(nullptr);
}

#else

#include <QTemporaryFile>

struct TrustedCertificate::Private {
    QTemporaryFile file;
    QString error;
};

bool TrustedCertificate::allowed()
{
    return true;
}

TrustedCertificate::TrustedCertificate(const std::string &pem) : d(std::make_unique<Private>())
{
    if (!d->file.open() || d->file.write(pem.data(), qint64(pem.size())) != qint64(pem.size())) {
        d->error = d->file.errorString();
        return;
    }
    d->file.close();
    qputenv("SSL_CERT_FILE", d->file.fileName().toUtf8());
}

TrustedCertificate::~TrustedCertificate()
{
    qunsetenv("SSL_CERT_FILE");
}

#endif

QString TrustedCertificate::error() const
{
    return d->error;
}
