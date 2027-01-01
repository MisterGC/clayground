// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// In a headset CadView3D leaves out the cells nobody sees (#856). Here a head
// turns fast, the picture comes two pictures later than the look that decided,
// and every corner that one of the two eyes then sees has to be drawn.

#include "cadpieces.h"
#include "dxfreader.h"

#include <QQuaternion>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <QThreadPool>
#include <QtMath>

#include <atomic>
#include <cstring>
#include <new>

using namespace Clayground::Cad;

namespace {

class File : public QObject, public DrawingSource
{
    Q_OBJECT
    Q_INTERFACES(Clayground::Cad::DrawingSource)
public:
    File() : drawing_(std::make_shared<Drawing>(
                 readDxfFile(QStringLiteral(CLAY_CAD_TEST_DATA "/plant-small.dxf")).drawing)) {}
    const Drawing &drawing() const override { return *drawing_; }
    std::shared_ptr<const Drawing> sharedDrawing() const override { return drawing_; }
    std::shared_ptr<const Drawing> drawing_;
};

// The drawing is in millimetres with Z up
constexpr double kCm = 10;

struct Look
{
    QVector3D head, ahead, above, side;
};
Look lookAt(const QVector3D &head, double yaw, double pitch)
{
    const QQuaternion turn = QQuaternion::fromAxisAndAngle(0, 0, 1, float(yaw))
                             * QQuaternion::fromAxisAndAngle(0, 1, 0, float(pitch));
    return {head, turn * QVector3D(1, 0, 0), turn * QVector3D(0, 0, 1), turn * QVector3D(0, -1, 0)};
}

// What a Quest 3 shows of one eye, at the most: 55 degrees to either side, and
// 48 up and down
bool sees(const Look &look, double eye, const QVector3D &p)
{
    const QVector3D way = p - (look.head + look.side * float(eye));
    const double far = QVector3D::dotProduct(way, look.ahead);
    return far > 5 * kCm && qAbs(QVector3D::dotProduct(way, look.side)) < far * qTan(qDegreesToRadians(55.))
           && qAbs(QVector3D::dotProduct(way, look.above)) < far * qTan(qDegreesToRadians(48.));
}

} // namespace

class TstCadPieces : public QObject
{
    Q_OBJECT

private slots:
    void surfaces_that_fail_end_the_wait();
    void a_new_file_breaks_the_old_one_off();
    void nothing_pops_in_when_the_head_turns_data();
    void nothing_pops_in_when_the_head_turns();
};

// Whoever waits for the surfaces, as the lines do, must not wait for ever
void TstCadPieces::surfaces_that_fail_end_the_wait()
{
    File file;
    QVERIFY(file.drawing().triangleCount() > 20000);
    CadPieces pieces;
    pieces.setBuilder([](const Drawing &, const CadBuildOptions &) -> CadBuild { throw std::bad_alloc(); });
    QSignalSpy building(&pieces, &CadPieces::buildingChanged);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("only the lines show")));
    pieces.build(&file, 30);
    QVERIFY(pieces.building());
    QTRY_VERIFY_WITH_TIMEOUT(!pieces.building(), 20000);
    QCOMPARE(building.size(), 2);
    QCOMPARE(pieces.pieces().size(), 0);
    QCOMPARE(pieces.lines().value(QStringLiteral("count")).toInt(), file.drawing().polylineCount());
    QVERIFY(pieces.cast({0, 0, 1e5}, {0, 0, -1}, 1e6).isEmpty());
    // And the next one is as if nothing had been
    pieces.setBuilder(buildCadPieces);
    pieces.build(&file, 30);
    QTRY_VERIFY_WITH_TIMEOUT(!pieces.building(), 20000);
    QVERIFY(!pieces.pieces().isEmpty());
}

void TstCadPieces::a_new_file_breaks_the_old_one_off()
{
    File file;
    CadPieces pieces;
    std::atomic<int> begun = 0;
    // The first one goes on until somebody breaks it off
    pieces.setBuilder([&begun](const Drawing &d, const CadBuildOptions &options) {
        if (++begun == 1)
            while (!*options.cancelled)
                QThread::msleep(1);
        return buildCadPieces(d, options);
    });
    pieces.build(&file, 30);
    QTRY_COMPARE(begun.load(), 1);
    QSignalSpy building(&pieces, &CadPieces::buildingChanged);
    pieces.build(&file, 30);
    QVERIFY(pieces.building());
    QTRY_VERIFY_WITH_TIMEOUT(!pieces.building(), 20000);
    QCOMPARE(building.size(), 1);
    QVERIFY(!pieces.pieces().isEmpty());
    QCOMPARE(pieces.shownTriangles(), file.drawing().triangleCount());

    // By no file at all: nobody waits any more either
    begun = 0;
    pieces.build(&file, 30);
    QTRY_COMPARE(begun.load(), 1);
    pieces.build(nullptr, 30);
    QVERIFY(!pieces.building());
    QCOMPARE(pieces.lines().value(QStringLiteral("count")).toInt(), 0);
    QThreadPool::globalInstance()->waitForDone();
}

void TstCadPieces::nothing_pops_in_when_the_head_turns_data()
{
    QTest::addColumn<double>("yawRate");    // degrees a second
    QTest::addColumn<double>("pitchRate");
    QTest::addColumn<QVector3D>("head");
    const QVector3D middle(0, 0, -500), between(-4000, 1200, -500), above(2000, -1000, 2500);
    QTest::newRow("to the left") << 400. << 0. << middle;
    QTest::newRow("to the right") << -400. << 0. << between;
    QTest::newRow("up and down") << 90. << 400. << between;
    QTest::newRow("both, from above") << 300. << 200. << above;
    QTest::newRow("still") << 20. << 0. << middle;
}

void TstCadPieces::nothing_pops_in_when_the_head_turns()
{
    QFETCH(double, yawRate);
    QFETCH(double, pitchRate);
    QFETCH(QVector3D, head);
    File file;
    CadPieces pieces;
    pieces.setProperty("cellTriangles", 1500);
    pieces.build(&file, 30);
    QTRY_VERIFY_WITH_TIMEOUT(!pieces.building(), 20000);
    QVERIFY(pieces.pieces().size() > 20);

    // Some corners of each cell, where they stand
    QList<QList<QVector3D>> corners;
    for (const CadPiece *piece : pieces.pieces()) {
        QList<QVector3D> some;
        const QByteArray &v = piece->data().vertices;
        for (qsizetype at = 0; at < v.size(); at += 17 * CadPieceData::kStride) {
            float p[3];
            std::memcpy(p, v.constData() + at, sizeof p);
            some << QVector3D(p[0], p[1], p[2]);
        }
        corners << some;
    }

    const double frame = 1 / 72.;
    const auto at = [&](int n) {
        const double t = n * frame;
        // A head nods to and fro
        return lookAt(head, yawRate * t, 50 * qSin(pitchRate / 50 * t));
    };
    qint64 drawn = 0, all = 0, seen = 0;
    for (int n = 0; n < 144; ++n) {
        const Look decided = at(n), shown = at(n + 2);
        pieces.lookFromHead(decided.head, decided.ahead, decided.above, kCm);
        for (qsizetype i = 0; i < corners.size(); ++i) {
            const bool visible = pieces.pieces().at(i)->visible();
            drawn += visible;
            ++all;
            for (const QVector3D &p : corners.at(i))
                if (sees(shown, -3.5 * kCm, p) || sees(shown, 3.5 * kCm, p)) {
                    ++seen;
                    QVERIFY2(visible, qPrintable(QStringLiteral("picture %1, cell %2").arg(n).arg(i)));
                }
        }
    }
    qInfo().noquote() << QStringLiteral("%1 % of the cells drawn").arg(100. * double(drawn) / double(all), 0, 'f', 0);
    QVERIFY(seen > 1000);
    // And it spares something
    QVERIFY(drawn < all * 3 / 4);
}

QTEST_MAIN(TstCadPieces)
#include "tst_cadpieces.moc"
