// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The certificates a device trusts, read from folders laid out as Android's
// (#702): a file each, with a readable dump behind the certificate. What
// Mbed TLS makes of them is tst_cloud_signaling's.

#include "cacertificates.h"

#include <QTemporaryDir>
#include <QTest>

using namespace clay::network;

namespace {

QByteArray certificate(const QByteArray &content)
{
    return "-----BEGIN CERTIFICATE-----\n" + content + "\n-----END CERTIFICATE-----";
}

bool write(const QString &path, const QByteArray &text)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
}

} // namespace

class TestCaCertificates : public QObject
{
    Q_OBJECT

private slots:
    void aDumpBehindTheCertificateIsLeftOut()
    {
        QCOMPARE(certificatesIn(certificate("AAAA") + "\nCertificate:\n    Data:\n"),
                 certificate("AAAA") + "\n");
        QCOMPARE(certificatesIn("x" + certificate("AAAA") + "\r\n" + certificate("BBBB")),
                 certificate("AAAA") + "\n" + certificate("BBBB") + "\n");
        QCOMPARE(certificatesIn("-----BEGIN CERTIFICATE-----\ncut off"), QByteArray());
        QCOMPARE(certificatesIn(""), QByteArray());
    }

    void theFirstPlaceWithCertificatesCounts()
    {
        QTemporaryDir empty, updated, old;
        QVERIFY(write(empty.filePath("readme"), "no certificate"));
        QVERIFY(write(updated.filePath("00673b5b.0"), certificate("NEW1") + "\nCertificate:\n"));
        QVERIFY(write(updated.filePath("04f60c28.0"), certificate("NEW2")));
        QVERIFY(write(old.filePath("00673b5b.0"), certificate("OLD")));

        QCOMPARE(certificatesFrom({empty.filePath("missing"), empty.path(), updated.path(), old.path()}),
                 certificate("NEW1") + "\n" + certificate("NEW2") + "\n");
        QCOMPARE(certificatesFrom({old.filePath("00673b5b.0")}), certificate("OLD") + "\n");
        QCOMPARE(certificatesFrom({empty.path()}), QByteArray());
    }
};

QTEST_GUILESS_MAIN(TestCaCertificates)
#include "tst_ca_certificates.moc"
