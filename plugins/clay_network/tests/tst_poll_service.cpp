// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// libdatachannel's poll thread serves the sockets of every connection. It
// has to go on when one of them was closed: on Windows it ended, and no
// network could be opened until a restart (#421).

#include "impl/pollservice.hpp"

#include <QTest>

#include <atomic>
#include <cstring>
#include <stdexcept>

using rtc::impl::PollService;

namespace {

// A UDP socket on the loopback interface that is connected to itself
class SelfSocket
{
public:
    SelfSocket()
    {
        sock_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t len = sizeof(addr);
        auto *sa = reinterpret_cast<struct sockaddr *>(&addr);
        if (sock_ == INVALID_SOCKET || ::bind(sock_, sa, len) != 0
            || ::getsockname(sock_, sa, &len) != 0 || ::connect(sock_, sa, len) != 0)
            throw std::runtime_error("no loopback socket");
    }
    ~SelfSocket() { close(); }

    socket_t get() const { return sock_; }
    void send() { ::send(sock_, "x", 1, 0); }
    void receive() { char c; ::recv(sock_, &c, 1, 0); }
    void close()
    {
        if (open_)
            ::closesocket(sock_);
        open_ = false;
    }

private:
    socket_t sock_;
    bool open_ = true;
};

}

class TestPollService : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
#ifdef _WIN32
        WSADATA data;
        QCOMPARE(WSAStartup(MAKEWORD(2, 2), &data), 0);
#endif
    }

    void init() { PollService::Instance().start(); }
    void cleanup() { PollService::Instance().join(); }

    void servesTheOthersAfterOneWasClosedWhileItWaits()
    {
        SelfSocket closed;
        SelfSocket other;
        watch(closed);
        QVERIFY(isServed(other));

        closed.close();
        QTest::qWait(100);
        PollService::Instance().remove(closed.get());

        QVERIFY(isServed(other));
    }

    // Closed after the thread listed its sockets and before it waits on
    // them. That moment is too short to hit on purpose; a socket that is
    // closed already when it is listed looks the same to the thread.
    void servesTheOthersAfterOneWasClosedBeforeItWaits()
    {
        SelfSocket closed;
        SelfSocket other;
        QVERIFY(isServed(other));

        closed.close();
        watch(closed);
        QTest::qWait(100);
        PollService::Instance().remove(closed.get());

        QVERIFY(isServed(other));
    }

private:
    void watch(const SelfSocket &socket)
    {
        PollService::Instance().add(socket.get(), {PollService::Direction::In, std::nullopt,
                                                   [](PollService::Event) {}});
    }

    // Whether the thread reports data that arrives on the socket
    bool isServed(SelfSocket &socket)
    {
        std::atomic_bool arrived{false};
        PollService::Instance().add(socket.get(), {PollService::Direction::In, std::nullopt,
            [&](PollService::Event event) {
                if (event != PollService::Event::In)
                    return;
                socket.receive();
                arrived = true;
            }});
        socket.send();
        const bool served = QTest::qWaitFor([&] { return arrived.load(); }, 3000);
        // Waits for a callback that is running, so none outlives this call
        PollService::Instance().remove(socket.get());
        return served;
    }
};

QTEST_GUILESS_MAIN(TestPollService)
#include "tst_poll_service.moc"
