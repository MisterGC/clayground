// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QString>
#include <QStringList>

// The relay server a session over the internet goes through where a network
// lets no direct connection come about (#797), from the JSON file --relay
// names:
//
//   {
//     "address":  "turn:relay.example.org:3478",
//     "username": "anna",
//     "password": "..."
//   }
//
// Only the host has one: whoever joins reaches it at the address the relay
// gives the host, and needs no login for that. So the login goes to nobody.
struct RelaySettings
{
    // Where they are from
    QString file;
    QString address;
    QString username;
    QString password;

    // With a file that cannot be used, *error says why and the result is not
    // valid. The file must not lie beside or below one of these sandboxes: that
    // folder goes to whoever joins.
    static RelaySettings read(const QString& file, const QStringList& sandboxes, QString* error);
    bool isValid() const { return !address.isEmpty(); }
};
