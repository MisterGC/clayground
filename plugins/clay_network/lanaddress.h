// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

// The address this device has on its local network, header only.

#include <QHostAddress>
#include <QNetworkInterface>
#include <QString>

namespace clay::network {

inline bool isPrivateIPv4(const QHostAddress &address)
{
    // RFC 1918
    return address.isInSubnet(QHostAddress(QStringLiteral("192.168.0.0")), 16)
        || address.isInSubnet(QHostAddress(QStringLiteral("10.0.0.0")), 8)
        || address.isInSubnet(QHostAddress(QStringLiteral("172.16.0.0")), 12);
}

inline QHostAddress lanAddress()
{
    // The first private address; else any that is not loopback, a VPN's for
    // example, which is better than nothing
    QHostAddress any(QHostAddress::LocalHost);
    bool found = false;
    const QList<QHostAddress> addresses = QNetworkInterface::allAddresses();
    for (const QHostAddress &address : addresses) {
        if (address.protocol() != QAbstractSocket::IPv4Protocol || address.isLoopback())
            continue;
        if (isPrivateIPv4(address))
            return address;
        if (!found) {
            any = address;
            found = true;
        }
    }
    return any;
}

// Whether this address is in the network this device is in. A computer has an
// IPv6 address there that is known all over the internet.
inline bool isNearby(const QHostAddress &address)
{
    if (address.isLoopback() || address.isLinkLocal() || address.isPrivateUse())
        return true;
    // Not called `interface`, which windows.h makes something else of
    const QList<QNetworkInterface> all = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &one : all) {
        const QList<QNetworkAddressEntry> entries = one.addressEntries();
        for (const QNetworkAddressEntry &entry : entries)
            if (entry.prefixLength() > 0 && address.isInSubnet(entry.ip(), entry.prefixLength()))
                return true;
    }
    return false;
}

} // namespace clay::network
