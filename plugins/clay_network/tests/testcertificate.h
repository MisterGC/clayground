// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

// Certificates for the TLS servers of the tests, made while they run

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <cstdint>
#include <memory>
#include <string>

// A certificate and its key
struct Identity {
    std::shared_ptr<EVP_PKEY> key;
    std::shared_ptr<X509> cert;

    std::string certPem() const
    {
        return pem([this](BIO *b) { PEM_write_bio_X509(b, cert.get()); });
    }
    std::string keyPem() const
    {
        return pem([this](BIO *b) {
            PEM_write_bio_PrivateKey(b, key.get(), nullptr, nullptr, 0, nullptr, nullptr);
        });
    }

private:
    template <typename Write> static std::string pem(Write write)
    {
        BIO *bio = BIO_new(BIO_s_mem());
        write(bio);
        char *data = nullptr;
        const long len = BIO_get_mem_data(bio, &data);
        std::string out(data, static_cast<size_t>(len));
        BIO_free(bio);
        return out;
    }
};

// A certificate is valid now, was until an hour ago, or will be from tomorrow on
enum class Validity { Now, Over, NotYet };

struct CertificateOptions {
    const char *subject = "localhost";
    const char *names = nullptr;       // the hosts it is for
    const Identity *issuer = nullptr;  // none: it signs itself
    bool authority = false;
    Validity validity = Validity::Now;
};

inline Identity makeCertificate(const CertificateOptions &opt)
{
    Identity id;
    id.key.reset(EVP_RSA_gen(2048), EVP_PKEY_free);
    id.cert.reset(X509_new(), X509_free);
    X509 *cert = id.cert.get();
    X509_set_version(cert, 2);
    uint32_t serial = 0;
    RAND_bytes(reinterpret_cast<unsigned char *>(&serial), sizeof(serial));
    ASN1_INTEGER_set_uint64(X509_get_serialNumber(cert), serial);
    const long end = opt.validity == Validity::Over     ? -3600
                     : opt.validity == Validity::NotYet ? 3600 * 49
                                                        : 3600 * 24;
    X509_gmtime_adj(X509_getm_notBefore(cert), end - 3600 * 25);
    X509_gmtime_adj(X509_getm_notAfter(cert), end);
    X509_set_pubkey(cert, id.key.get());
    // A name of its own: OpenSSL 4 hands the certificate's subject name out
    // read-only (#527)
    X509_NAME *name = X509_NAME_new();
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
                               reinterpret_cast<const unsigned char *>(opt.subject), -1, -1, 0);
    X509_set_subject_name(cert, name);
    X509_set_issuer_name(cert, opt.issuer ? X509_get_subject_name(opt.issuer->cert.get()) : name);
    X509_NAME_free(name);
    X509V3_CTX ctx;
    X509V3_set_ctx_nodb(&ctx);
    X509V3_set_ctx(&ctx, opt.issuer ? opt.issuer->cert.get() : cert, cert, nullptr, nullptr, 0);
    const auto extend = [&](int nid, const char *value) {
        X509_EXTENSION *ext = X509V3_EXT_nconf_nid(nullptr, &ctx, nid, value);
        X509_add_ext(cert, ext, -1);
        X509_EXTENSION_free(ext);
    };
    if (opt.names)
        extend(NID_subject_alt_name, opt.names);
    if (opt.authority)
        extend(NID_basic_constraints, "critical,CA:TRUE");
    X509_sign(cert, opt.issuer ? opt.issuer->key.get() : id.key.get(), EVP_sha256());
    return id;
}
