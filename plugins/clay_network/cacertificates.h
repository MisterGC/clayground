// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

// The certificates this device trusts, as PEM text. OpenSSL finds them by
// itself; Mbed TLS, which libdatachannel uses on Android (#702), knows none
// and would refuse every server. Header only, Qt Core, so a test needs
// neither library.

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QStringList>

namespace clay::network {

// The certificates in a text, without what stands around them: an Android
// file has a readable dump of the certificate behind it.
inline QByteArray certificatesIn(const QByteArray &text)
{
    static const QByteArray kBegin = "-----BEGIN CERTIFICATE-----";
    static const QByteArray kEnd = "-----END CERTIFICATE-----";
    QByteArray out;
    qsizetype from = 0;
    while ((from = text.indexOf(kBegin, from)) >= 0) {
        const qsizetype end = text.indexOf(kEnd, from);
        if (end < 0)
            break;
        out += text.mid(from, end + kEnd.size() - from) + '\n';
        from = end + kEnd.size();
    }
    return out;
}

// Those of the first of these files and folders that holds any
inline QByteArray certificatesFrom(const QStringList &places)
{
    const auto read = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? certificatesIn(file.readAll()) : QByteArray();
    };
    for (const QString &place : places) {
        QByteArray found;
        if (QFileInfo(place).isDir()) {
            const QDir dir(place);
            for (const QString &name : dir.entryList(QDir::Files, QDir::Name))
                found += read(dir.filePath(name));
        } else {
            found = read(place);
        }
        if (!found.isEmpty())
            return found;
    }
    return {};
}

inline QByteArray systemCaCertificates()
{
#ifdef Q_OS_ANDROID
    // From Android 14 on they are part of a system module that is updated by
    // itself; the old folder is still there and may be out of date
    return certificatesFrom({"/apex/com.android.conscrypt/cacerts",
                             "/system/etc/security/cacerts"});
#else
    // A desktop build with Mbed TLS, for the tests: where OpenSSL looks, too
    QStringList places;
    for (const char *name : {"SSL_CERT_FILE", "SSL_CERT_DIR"})
        if (qEnvironmentVariableIsSet(name))
            places << qEnvironmentVariable(name);
    if (places.isEmpty())
        places << "/etc/ssl/cert.pem" << "/etc/ssl/certs/ca-certificates.crt";
    return certificatesFrom(places);
#endif
}

} // namespace clay::network
