// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUdpSocket>
#include <QVariantList>
#include <qqmlregistration.h>
#include <memory>

/*!
    \qmltype LanRooms
    \nativetype LanRooms
    \inqmlmodule Clayground.Network
    \brief Finds networks hosted on the same local network, so that nobody has
    to type a code.

    A host that wants to be found sets \l open and hands over its code. Whoever
    sets \l searching gets it in \l found and joins with it:

    \qml
    Network { id: net; signalingMode: Network.SignalingMode.Local; appId: "my-game" }

    LanRooms {
        appId: net.appId
        open: net.isHost && net.connected       // on the host
        code: net.networkId
        name: "Anna's room"
        searching: !net.connected               // on everybody else
    }

    Repeater {
        model: rooms.found                      // [{name, code, address}]
        Text {
            text: modelData.name
            textFormat: Text.PlainText          // it comes from another device
            TapHandler { onTapped: net.join(modelData.code) }
        }
    }
    \endqml

    The search asks into the local network once a second, by broadcast, and an
    open host answers whoever asked. Where broadcasts do not get through - some
    Wi-Fi access points hold them back - \l ask() asks one device directly, by
    the last number of its address, which the host reads off \l ownNumber.

    \section2 Who can join

    While \l open is true, the answer hands the network's code to every
    device on the local network that asks for the same \l appId. The secret in
    the code then keeps nobody out: use \l{Network::password}{a password} when
    not everybody there may join. A network that is not \c open is not
    answered for.

    \section2 On Android

    Android holds broadcasts back from an app that has not asked for them. An
    open host asks, which needs the permission
    \c android.permission.CHANGE_WIFI_MULTICAST_STATE in the app's manifest:
    \c{ANDROID_PERMISSIONS CHANGE_WIFI_MULTICAST_STATE} in the \c clay_app()
    call. Android grants it without a question. Without it the host is only
    found with \l ask().

    Desktop and mobile only: a browser page cannot send such messages, and the
    type does not exist there.

    \sa Network
*/
class LanRooms : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /*!
        \qmlproperty string LanRooms::appId
        \brief Names the app; only hosts of the same one are found. Use the
        \l Network's.
    */
    Q_PROPERTY(QString appId READ appId WRITE setAppId NOTIFY appIdChanged)
    /*!
        \qmlproperty bool LanRooms::open
        \brief Whether this device answers for its network. Default false.
    */
    Q_PROPERTY(bool open READ isOpen WRITE setOpen NOTIFY openChanged)
    /*!
        \qmlproperty string LanRooms::code
        \brief The code an open host hands out, \l{Network::networkId}. Only a
        LAN code is; for any other there is no answer.
    */
    Q_PROPERTY(QString code READ code WRITE setCode NOTIFY codeChanged)
    /*!
        \qmlproperty string LanRooms::name
        \brief What the others see the network as, up to 40 characters.
    */
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    /*!
        \qmlproperty bool LanRooms::searching
        \brief Whether this device looks for open networks. Default false,
        which empties \l found.
    */
    Q_PROPERTY(bool searching READ isSearching WRITE setSearching NOTIFY searchingChanged)
    /*!
        \qmlproperty list LanRooms::found
        \readonly
        \brief The open networks: objects with \c name, \c code and
        \c address, by name. One that has not answered for 3.5 s is gone.

        A name comes from outside, from whatever device answered. Show it as
        plain text: \c {textFormat: Text.PlainText} on a \c Text.
    */
    Q_PROPERTY(QVariantList found READ found NOTIFY foundChanged)
    /*!
        \qmlproperty int LanRooms::ownNumber
        \readonly
        \brief The last number of this device's address on the local network,
        what somebody else gives to \l ask(). 0 when it has none.
    */
    Q_PROPERTY(int ownNumber READ ownNumber NOTIFY ownNumberChanged)
    /*!
        \qmlproperty enumeration LanRooms::trouble
        \readonly
        \brief Why others may not find this open network; for the app to say.

        \value LanRooms.NoTrouble
            It is found, or it is not \l open.
        \value LanRooms.PortTaken
            Another program on this device has the \l port: nobody finds the
            network, with \l ask() neither. Open it again once that program
            has ended.
        \value LanRooms.NoBroadcasts
            Android holds broadcasts back, for example because the app lacks
            the permission above: only \l ask() finds the network.
    */
    Q_PROPERTY(Trouble trouble READ trouble NOTIFY troubleChanged)
    /*!
        \qmlproperty int LanRooms::port
        \brief The UDP port the search uses, 47702 by default. The same on
        every device.
    */
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)

public:
    enum Trouble { NoTrouble, PortTaken, NoBroadcasts };
    Q_ENUM(Trouble)

    explicit LanRooms(QObject *parent = nullptr);
    ~LanRooms() override;

    QString appId() const { return appId_; }
    void setAppId(const QString &appId);
    bool isOpen() const { return open_; }
    void setOpen(bool open);
    QString code() const { return code_; }
    void setCode(const QString &code);
    QString name() const { return name_; }
    void setName(const QString &name);
    bool isSearching() const { return searching_; }
    void setSearching(bool searching);
    QVariantList found() const { return found_; }
    int ownNumber() const { return ownNumber_; }
    Trouble trouble() const { return trouble_; }
    int port() const { return port_; }
    void setPort(int port);

    /*!
        \qmlmethod bool LanRooms::ask(string address)
        \brief Asks this one device directly while \l searching, too.

        \a address is a whole address, or only its last number: the rest is
        then this device's own. False when it is neither.
    */
    Q_INVOKABLE bool ask(const QString &address);

signals:
    void appIdChanged();
    void openChanged();
    void codeChanged();
    void nameChanged();
    void searchingChanged();
    void foundChanged();
    void ownNumberChanged();
    void portChanged();
    void troubleChanged();

private:
    struct Room {
        QString name;
        QString code;
        QHostAddress address;
        qint64 heardAt;
    };

    void listen();
    void answer();
    void search();
    void hear();
    void publish();
    void updateOwnNumber();
    void setTrouble(Trouble trouble);

    QString appId_;
    QString code_;
    QString name_;
    bool open_ = false;
    bool searching_ = false;
    int port_ = 47702;
    int ownNumber_ = 0;
    Trouble trouble_ = NoTrouble;
    QVariantList found_;
    // By what stays the same when a host answers on two addresses
    QHash<QString, Room> rooms_;
    QSet<QHostAddress> asked_;
    QElapsedTimer clock_;
    QTimer tick_;
    std::unique_ptr<QUdpSocket> host_;
    std::unique_ptr<QUdpSocket> seeker_;
    struct Broadcasts;
    std::unique_ptr<Broadcasts> broadcasts_;
};
