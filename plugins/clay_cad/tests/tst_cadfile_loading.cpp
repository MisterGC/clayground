// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// How CadFile loads (#855): a small file at once, a large one on another
// thread with a progress while the event loop goes on, and a DWG through the
// dojo's converter, for which a stand-in is put where the dojo puts its own.
// The files are written by the test. No window.

#include "cadfile.h"
#include "dxfreader.h"
#include "readyfile.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

namespace {

QString data(const char *name)
{
    return QStringLiteral(CLAY_CAD_TEST_DATA "/") + QLatin1String(name);
}

// A drawing with this many blocks of two faces, each a part
QByteArray drawing(int parts)
{
    QByteArray out = "0\nSECTION\n2\nHEADER\n9\n$INSUNITS\n70\n6\n0\nENDSEC\n"
                     "0\nSECTION\n2\nBLOCKS\n0\nBLOCK\n2\nTile\n"
                     "0\n3DFACE\n8\n0\n11\n1\n12\n1\n22\n1\n23\n1\n0\nENDBLK\n0\nENDSEC\n"
                     "0\nSECTION\n2\nENTITIES\n";
    for (int i = 0; i < parts; ++i)
        out += "0\nINSERT\n5\n" + QByteArray::number(i + 16, 16) + "\n8\nTiles\n2\nTile\n10\n"
               + QByteArray::number(i % 100 * 2) + "\n20\n" + QByteArray::number(i / 100 * 2)
               + "\n30\n0\n";
    return out + "0\nENDSEC\n0\nEOF\n";
}

// What the dojo puts on the application object
class Converter : public QObject
{
    Q_OBJECT

public:
    QVariantMap result;
    int atOnce = 0, later = 0;
    QString asked;

    Q_INVOKABLE QVariantMap convert(const QString &)
    {
        ++atOnce;
        return result;
    }
    Q_INVOKABLE void convertLater(const QString &path)
    {
        ++later;
        asked = path;
    }

signals:
    void finished(const QString &dwgPath, const QVariantMap &result);
};

} // namespace

class TstCadFileLoading : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void a_small_file_is_there_at_once();
    void a_large_file_is_read_beside_the_event_loop();
    void a_large_file_gives_what_a_small_one_gives();
    void a_damaged_large_file_ends_with_a_message();
    void a_small_file_that_multiplies_does_not_hold_the_scene_up();
    void another_source_wins_over_the_one_being_read();
    void gone_while_it_is_read();
    void a_converter_that_loses_bodies_is_named();
    void a_large_dwg_is_waited_for();
    void the_second_start_reads_no_cad_file_data();
    void the_second_start_reads_no_cad_file();
    void a_dwg_is_converted_once();
    void what_was_kept_and_is_damaged_is_read_anew();
    void a_guest_has_no_cad_file();
    void a_ready_file_is_a_source_too();

private:
    QString write(const QString &name, const QByteArray &content);
    QTemporaryDir dir_;
    QString large_;
};

QString TstCadFileLoading::write(const QString &name, const QByteArray &content)
{
    const QString path = dir_.filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(content) != content.size())
        return {};
    return path;
}

void TstCadFileLoading::initTestCase()
{
    QVERIFY(dir_.isValid());
    large_ = write(QStringLiteral("large.dxf"), drawing(60000));
    QVERIFY(QFileInfo(large_).size() > 2 << 20);
}

void TstCadFileLoading::a_small_file_is_there_at_once()
{
    CadFile file;
    file.componentComplete();
    QSignalSpy status(&file, &CadFile::statusChanged);
    file.setSource(QUrl::fromLocalFile(data("blocks.dxf")));
    QCOMPARE(file.status(), CadFile::Ready);
    QCOMPARE(file.progress(), 1.0);
    QCOMPARE(status.count(), 1);
    QVERIFY(file.partCount() > 0);
}

void TstCadFileLoading::a_large_file_is_read_beside_the_event_loop()
{
    CadFile file;
    file.componentComplete();
    QList<CadFile::Status> statuses;
    QList<double> steps;
    int drawings = 0;
    connect(&file, &CadFile::statusChanged, this, [&] { statuses << file.status(); });
    connect(&file, &CadFile::progressChanged, this, [&] { steps << file.progress(); });
    connect(&file, &CadFile::drawingChanged, this, [&] { ++drawings; });
    int ticks = 0;
    QTimer clock;
    connect(&clock, &QTimer::timeout, this, [&] { ++ticks; });
    clock.start(1);
    QEventLoop loop;
    connect(&file, &CadFile::drawingChanged, &loop, [&] {
        if (file.status() != CadFile::Loading)
            loop.quit();
    });
    QTimer::singleShot(60000, &loop, &QEventLoop::quit);

    QElapsedTimer call;
    call.start();
    file.setSource(QUrl::fromLocalFile(large_));
    const qint64 held = call.elapsed();
    QCOMPARE(file.status(), CadFile::Loading);
    QCOMPARE(file.partCount(), 0);
    QCOMPARE(ticks, 0);
    loop.exec();
    QCOMPARE(file.status(), CadFile::Ready);
    const qint64 took = call.elapsed();

    QCOMPARE(statuses, (QList<CadFile::Status>{CadFile::Loading, CadFile::Ready}));
    QCOMPARE(drawings, 2);
    QCOMPARE(file.partCount(), 60000);
    QVERIFY(steps.size() > 5);
    QVERIFY(std::is_sorted(steps.begin(), steps.end()));
    QCOMPARE(steps.last(), 1.0);
    // The event loop ran meanwhile, and naming the file took next to nothing
    // of the time that reading it did
    QVERIFY2(ticks > 5, qPrintable(QStringLiteral("%1 ticks in %2 ms").arg(ticks).arg(took)));
    QVERIFY2(held <= took / 4 + 5,
             qPrintable(QStringLiteral("%1 of %2 ms").arg(held).arg(took)));
}

void TstCadFileLoading::a_large_file_gives_what_a_small_one_gives()
{
    // The same drawing, once small and once made large by a comment
    QFile f(data("blocks.dxf"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray content = f.readAll();
    QByteArray padded;
    for (int i = 0; i < 40000; ++i)
        padded += "999\nnothing of the drawing is in here\n";
    padded += content;
    CadFile small, large;
    small.componentComplete();
    large.componentComplete();
    small.setSource(QUrl::fromLocalFile(data("blocks.dxf")));
    large.setSource(QUrl::fromLocalFile(write(QStringLiteral("padded.dxf"), padded)));
    QCOMPARE(large.status(), CadFile::Loading);
    QTRY_COMPARE_WITH_TIMEOUT(large.status(), CadFile::Ready, 60000);
    QCOMPARE(large.layers(), small.layers());
    QCOMPARE(large.parts(), small.parts());
    QCOMPARE(large.warnings(), small.warnings());
    for (const QVariant &l : small.layers()) {
        const QString name = l.toMap().value(QStringLiteral("name")).toString();
        // Twice: the buffers made beside the reading are given away once
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(large.triangles(name), small.triangles(name));
            QCOMPARE(large.lines(name), small.lines(name));
        }
    }
    QCOMPARE(large.triangles(), small.triangles());
}

void TstCadFileLoading::a_damaged_large_file_ends_with_a_message()
{
    QByteArray damaged = drawing(60000);
    damaged.truncate(damaged.size() / 2);
    damaged += "\nthis is no group code\n";
    CadFile file;
    file.componentComplete();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("CadFile: damaged.dxf")));
    file.setSource(QUrl::fromLocalFile(write(QStringLiteral("damaged.dxf"), damaged)));
    QCOMPARE(file.status(), CadFile::Loading);
    QTRY_COMPARE_WITH_TIMEOUT(file.status(), CadFile::Error, 60000);
    QVERIFY2(file.errorString().contains(QLatin1String("line ")), qPrintable(file.errorString()));
    QCOMPARE(file.partCount(), 0);
    // And the next one is read as if nothing had been
    file.setSource(QUrl::fromLocalFile(data("meshes.dxf")));
    QCOMPARE(file.status(), CadFile::Ready);
    QCOMPARE(file.errorString(), QString());
}

void TstCadFileLoading::a_small_file_that_multiplies_does_not_hold_the_scene_up()
{
    // Each block places the one before it ten times: two kilobytes ask for
    // more parts than there are limits for
    QByteArray dxf = "0\nSECTION\n2\nBLOCKS\n0\nBLOCK\n2\nB0\n0\nLINE\n8\n0\n11\n1\n0\nENDBLK\n";
    for (int i = 1; i <= 12; ++i)
        dxf += "0\nBLOCK\n2\nB" + QByteArray::number(i) + "\n0\nINSERT\n2\nB"
               + QByteArray::number(i - 1) + "\n8\n0\n70\n10\n44\n1\n0\nENDBLK\n";
    dxf += "0\nENDSEC\n0\nSECTION\n2\nENTITIES\n0\nINSERT\n2\nB12\n8\n0\n0\nENDSEC\n0\nEOF\n";
    CadFile file;
    file.componentComplete();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("more than 1000000")));
    QElapsedTimer call;
    call.start();
    file.setSource(QUrl::fromLocalFile(write(QStringLiteral("multiplies.dxf"), dxf)));
    // At once or in the background, as fast as the computer is; never long
    QVERIFY2(call.elapsed() < 5000, qPrintable(QString::number(call.elapsed())));
    QTRY_COMPARE_WITH_TIMEOUT(file.status(), CadFile::Error, 60000);
}

void TstCadFileLoading::another_source_wins_over_the_one_being_read()
{
    CadFile file;
    file.componentComplete();
    file.setSource(QUrl::fromLocalFile(large_));
    QCOMPARE(file.status(), CadFile::Loading);
    file.setSource(QUrl::fromLocalFile(data("meshes.dxf")));
    QCOMPARE(file.status(), CadFile::Ready);
    const int triangles = file.triangleCount();
    QTest::qWait(300);
    QCOMPARE(file.status(), CadFile::Ready);
    QCOMPARE(file.triangleCount(), triangles);
    QCOMPARE(file.progress(), 1.0);
}

void TstCadFileLoading::gone_while_it_is_read()
{
    for (int i = 0; i < 20; ++i) {
        auto file = std::make_unique<CadFile>();
        file->componentComplete();
        file->setSource(QUrl::fromLocalFile(large_));
        QTest::qWait(i);
        file.reset();
    }
    QTest::qWait(50);
}

void TstCadFileLoading::a_converter_that_loses_bodies_is_named()
{
    Converter converter;
    qApp->setProperty("clayDwgConverter", QVariant::fromValue<QObject *>(&converter));
    // As dwg2dxf of LibreDWG 0.15 writes a solid body
    const QString dxf = write(QStringLiteral("converted.dxf"),
                              "0\nSECTION\n2\nENTITIES\n0\n3DSOLID\n5\n103\n100\nAcDbEntity\n8\n0\n"
                              "100\nAcDbModelerGeometry\n2\n{00000000-0000-0000-0000-000000000103}"
                              "\n100\nAcDb3dSolid\n350\n0\n0\nENDSEC\n0\nEOF\n");
    converter.result = {{QStringLiteral("file"), dxf}};
    CadFile file;
    file.componentComplete();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(
        "house.dwg - the converter wrote 1 solid bodies without their shape.*DXF 2013")));
    file.setSource(QUrl::fromLocalFile(write(QStringLiteral("house.dwg"), "AC1032")));
    qApp->setProperty("clayDwgConverter", QVariant());
    QCOMPARE(file.status(), CadFile::Ready);
    QCOMPARE(converter.atOnce, 1);
    QVERIFY(file.warnings().first().contains(QLatin1String("the converter wrote")));
    QCOMPARE(file.incompletePartCount(), 1);

    // The same in a DXF is the file's own matter
    file.setSource(QUrl::fromLocalFile(dxf));
    QVERIFY(!file.warnings().first().contains(QLatin1String("converter")));
}

void TstCadFileLoading::a_large_dwg_is_waited_for()
{
    Converter converter;
    qApp->setProperty("clayDwgConverter", QVariant::fromValue<QObject *>(&converter));
    const QString dwg = write(QStringLiteral("large.dwg"), QByteArray(3 << 20, 'x'));
    CadFile file;
    file.componentComplete();
    file.setSource(QUrl::fromLocalFile(dwg));
    qApp->setProperty("clayDwgConverter", QVariant());
    QCOMPARE(file.status(), CadFile::Loading);
    QCOMPARE(converter.later, 1);
    QCOMPARE(converter.atOnce, 0);
    QCOMPARE(converter.asked, dwg);
    emit converter.finished(QStringLiteral("/another.dwg"), {{QStringLiteral("error"), "no"}});
    QCOMPARE(file.status(), CadFile::Loading);
    emit converter.finished(dwg, {{QStringLiteral("file"), large_}});
    QCOMPARE(file.status(), CadFile::Loading);
    QTRY_COMPARE_WITH_TIMEOUT(file.status(), CadFile::Ready, 60000);
    QCOMPARE(file.partCount(), 60000);
    // One that comes again is not for this file any more
    emit converter.finished(dwg, {{QStringLiteral("error"), "late"}});
    QCOMPARE(file.status(), CadFile::Ready);
}

// Stands for tools/session/cadstore.h
class Store : public QObject
{
    Q_OBJECT
public:
    Store() { qApp->setProperty("clayCadStore", QVariant::fromValue<QObject *>(this)); }
    ~Store() override { qApp->setProperty("clayCadStore", QVariant()); }
    QVariantMap answer;
    QStringList settledWith;

    Q_INVOKABLE QVariantMap ready(const QString &, double) { return answer; }
    Q_INVOKABLE void settled(const QString &path, double, const QString &why)
    {
        settledWith << QFileInfo(path).fileName() + QLatin1Char('|') + why;
    }
};

void TstCadFileLoading::the_second_start_reads_no_cad_file_data()
{
    QTest::addColumn<QByteArray>("content");
    QFile small(data("blocks.dxf"));
    QVERIFY(small.open(QIODevice::ReadOnly));
    QTest::newRow("small") << small.readAll();
    QTest::newRow("large") << drawing(60000);
}

void TstCadFileLoading::the_second_start_reads_no_cad_file()
{
    QFETCH(QByteArray, content);
    const QString source = write(QStringLiteral("plan.dxf"), content);
    const QString kept = dir_.filePath(QStringLiteral("kept.claycad"));
    QFile::remove(kept);
    Store store;
    store.answer = {{QStringLiteral("file"), kept}};
    CadFile first;
    first.componentComplete();
    first.setSource(QUrl::fromLocalFile(source));
    QTRY_COMPARE_WITH_TIMEOUT(first.status(), CadFile::Ready, 60000);
    QCOMPARE(store.settledWith, QStringList(QStringLiteral("plan.dxf|")));
    QVERIFY(QFileInfo::exists(kept));
    QCOMPARE(QDir(dir_.path()).entryList({QStringLiteral("kept*")}).size(), 1);

    // Another drawing under the same name, size and time: only who reads it finds
    // that out
    const QDateTime time = QFileInfo(source).lastModified();
    {
        QFile f(source);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(content.size(), 'x'));
        f.close();
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(time, QFileDevice::FileModificationTime));
    }
    CadFile second;
    second.componentComplete();
    second.setSource(QUrl::fromLocalFile(source));
    QTRY_COMPARE_WITH_TIMEOUT(second.status(), CadFile::Ready, 60000);
    QCOMPARE(second.parts(), first.parts());
    QCOMPARE(second.layers(), first.layers());
    QCOMPARE(second.triangles(), first.triangles());
    QCOMPARE(second.lines(), first.lines());
    QCOMPARE(second.unknownEntities(), first.unknownEntities());
    QCOMPARE(second.warnings(), first.warnings());
    QCOMPARE(second.origin(), first.origin());

    // Saved again, it is read again
    write(QStringLiteral("plan.dxf"), "0\nSECTION\n2\nENTITIES\n0\nLINE\n8\n0\n11\n1\n0\nENDSEC\n0\nEOF\n");
    second.reload();
    QTRY_COMPARE_WITH_TIMEOUT(second.status(), CadFile::Ready, 60000);
    QCOMPARE(second.polylineCount(), 1);
    QCOMPARE(second.meshCount(), 0);
    // And for another tolerance
    const QByteArray before = Clayground::Cad::readyMadeFrom(kept);
    second.setTolerance(0.5);
    QTRY_COMPARE_WITH_TIMEOUT(second.status(), CadFile::Ready, 60000);
    QVERIFY(Clayground::Cad::readyMadeFrom(kept) != before);
}

void TstCadFileLoading::a_dwg_is_converted_once()
{
    Store store;
    store.answer = {{QStringLiteral("file"), dir_.filePath(QStringLiteral("dwg.claycad"))}};
    const QString dwg = write(QStringLiteral("once.dwg"), "AC1032");
    Converter converter;
    converter.result = {{QStringLiteral("file"), data("blocks.dxf")}};
    qApp->setProperty("clayDwgConverter", QVariant::fromValue<QObject *>(&converter));
    for (int i = 0; i < 2; ++i) {
        CadFile file;
        file.componentComplete();
        file.setSource(QUrl::fromLocalFile(dwg));
        QCOMPARE(file.status(), CadFile::Ready);
        QVERIFY(file.partCount() > 0);
    }
    QCOMPARE(converter.atOnce, 1);
    qApp->setProperty("clayDwgConverter", QVariant());
}

void TstCadFileLoading::what_was_kept_and_is_damaged_is_read_anew()
{
    Store store;
    const QString kept = dir_.filePath(QStringLiteral("damaged.claycad"));
    store.answer = {{QStringLiteral("file"), kept}};
    const QString source = write(QStringLiteral("whole.dxf"), drawing(3));
    CadFile file;
    file.componentComplete();
    file.setSource(QUrl::fromLocalFile(source));
    QCOMPARE(file.status(), CadFile::Ready);
    QFile f(kept);
    QVERIFY(f.open(QIODevice::ReadWrite));
    QVERIFY(f.seek(f.size() / 2 + 40));
    f.write("damage");
    f.close();
    file.reload();
    QCOMPARE(file.status(), CadFile::Ready);
    QCOMPARE(file.partCount(), 3);
    QVERIFY(Clayground::Cad::readReadyFile(kept).ok);
    // Where nothing can be kept it is shown all the same
    store.answer = {{QStringLiteral("file"), dir_.filePath(QStringLiteral("no/folder/x.claycad"))}};
    store.settledWith.clear();
    file.reload();
    QCOMPARE(file.status(), CadFile::Ready);
    QCOMPARE(store.settledWith.size(), 1);
    QVERIFY(!store.settledWith.first().endsWith(QLatin1Char('|')));
}

void TstCadFileLoading::a_guest_has_no_cad_file()
{
    Store store;
    const QString given = dir_.filePath(QStringLiteral("given.claycad"));
    const auto read = Clayground::Cad::readDxfFile(data("blocks.dxf"));
    QVERIFY(Clayground::Cad::writeReadyFile(given, read.drawing, "whatever"));
    const QUrl source = QUrl::fromLocalFile(dir_.filePath(QStringLiteral("not-here.dxf")));
    store.answer = {{QStringLiteral("file"), given}, {QStringLiteral("given"), true}};
    CadFile file, real;
    file.componentComplete();
    real.componentComplete();
    file.setSource(source);
    QCOMPARE(file.status(), CadFile::Ready);
    store.answer = {};
    real.setSource(QUrl::fromLocalFile(data("blocks.dxf")));
    QCOMPARE(file.parts(), real.parts());

    // Damaged on purpose, and much too large
    QFile f(given);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("CLAYCAD\n" + QByteArray("\x01\0\0\0\0\0\0\0", 8) + QByteArray(50, '\xff'));
    f.close();
    store.answer = {{QStringLiteral("file"), given}, {QStringLiteral("given"), true}};
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("not-here.dxf - .*damaged")));
    file.reload();
    QCOMPARE(file.status(), CadFile::Error);
    QCOMPARE(file.partCount(), 0);
    Clayground::Cad::Drawing many;
    many.layers.resize(1);
    Clayground::Cad::Mesh m;
    m.positions.resize(9);
    m.indices.assign(3 * 100000, 0);
    many.meshes.push_back(m);
    Clayground::Cad::Placed p;
    p.mesh = 0;
    many.placed.assign(300, p);
    QVERIFY(Clayground::Cad::writeReadyFile(given, many, {}));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("more than 20000000 triangles")));
    file.reload();
    QTRY_COMPARE_WITH_TIMEOUT(file.status(), CadFile::Error, 60000);

    // And why there is none
    store.answer = {{QStringLiteral("error"), QStringLiteral("not-here.dxf is not in this session: too large")}};
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("too large")));
    file.reload();
    QCOMPARE(file.status(), CadFile::Error);
    QCOMPARE(file.errorString(), QStringLiteral("not-here.dxf is not in this session: too large"));
    QVERIFY(store.settledWith.isEmpty());
}

void TstCadFileLoading::a_ready_file_is_a_source_too()
{
    const QString ready = dir_.filePath(QStringLiteral("shipped.claycad"));
    const auto read = Clayground::Cad::readDxfFile(data("blocks.dxf"));
    QVERIFY(Clayground::Cad::writeReadyFile(ready, read.drawing, {}));
    Store store;
    store.answer = {{QStringLiteral("error"), QStringLiteral("is not asked")}};
    CadFile file;
    file.componentComplete();
    file.setSource(QUrl::fromLocalFile(ready));
    QCOMPARE(file.status(), CadFile::Ready);
    QCOMPARE(file.partCount(), int(read.drawing.parts.size()));
}

QTEST_GUILESS_MAIN(TstCadFileLoading)
#include "tst_cadfile_loading.moc"
