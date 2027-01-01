// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ClayDwgConverter without waiting (#855): convertLater() gives its result
// from the event loop, runs the program once for a file asked for twice, and
// once more when the file was saved meanwhile. The converter is this test
// itself: started with "-o <out> <in>" it takes its time and copies. So is
// the one of ClayDwgWriter (#857), which gets a "-y" before that.

#include <claydwgconverter.h>
#include <claydwgwriter.h>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <memory>
#include <optional>

class TstDwgConverter : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void comes_later_with_the_file();
    void is_not_converted_twice();
    void saved_meanwhile_is_converted_again();
    void says_why_not();
    void gone_while_it_runs();
    void writes_a_dwg();
    void keeps_the_old_dwg_when_it_fails();
    void writes_none_without_a_converter();

private:
    QString written(ClayDwgWriter& writer, const QString& to);
    bool write(const QByteArray& content, int secondsLater = 0);
    QByteArray read(const QString& path) const;
    QString command() const
    {
        return QLatin1Char('"') + QCoreApplication::applicationFilePath() + QLatin1Char('"');
    }
    std::unique_ptr<QTemporaryDir> dir_;
    QString dwg_;
};

void TstDwgConverter::init()
{
    dir_ = std::make_unique<QTemporaryDir>();
    QVERIFY(dir_->isValid());
    dwg_ = dir_->filePath(QStringLiteral("house.dwg"));
    QVERIFY(write("first"));
}

// The time is set, as two saves in a test can fall into one tick of a clock
bool TstDwgConverter::write(const QByteArray& content, int secondsLater)
{
    QFile f(dwg_);
    return f.open(QIODevice::WriteOnly) && f.write(content) == content.size() && f.flush()
           && f.setFileTime(QDateTime::currentDateTime().addSecs(secondsLater),
                            QFileDevice::FileModificationTime);
}

QByteArray TstDwgConverter::read(const QString& path) const
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("not there");
}

void TstDwgConverter::comes_later_with_the_file()
{
    ClayDwgConverter converter(command());
    converter.setOutputDir(dir_->filePath(QStringLiteral("out")));
    QSignalSpy finished(&converter, &ClayDwgConverter::finished);
    converter.convertLater(dwg_);
    QCOMPARE(finished.count(), 0);
    QVERIFY(finished.wait(20000));
    QCOMPARE(finished[0][0].toString(), dwg_);
    const QVariantMap result = finished[0][1].toMap();
    QCOMPARE(result.value("error").toString(), QString());
    QCOMPARE(read(result.value("file").toString()), QByteArray("first"));
    QCOMPARE(converter.runs(), 1);

    // What is current is not converted again, and still comes later
    converter.convertLater(dwg_);
    QCOMPARE(finished.count(), 1);
    QVERIFY(finished.wait(20000));
    QCOMPARE(converter.runs(), 1);
    // The way that waits takes the same file
    QCOMPARE(converter.convert(dwg_), result);
    QCOMPARE(converter.runs(), 1);
}

void TstDwgConverter::is_not_converted_twice()
{
    ClayDwgConverter converter(command());
    converter.setOutputDir(dir_->filePath(QStringLiteral("out")));
    QSignalSpy finished(&converter, &ClayDwgConverter::finished);
    converter.convertLater(dwg_);
    converter.convertLater(dwg_);
    QVERIFY(finished.wait(20000));
    QTest::qWait(50);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(converter.runs(), 1);
}

void TstDwgConverter::saved_meanwhile_is_converted_again()
{
    ClayDwgConverter converter(command());
    converter.setOutputDir(dir_->filePath(QStringLiteral("out")));
    QSignalSpy finished(&converter, &ClayDwgConverter::finished);
    converter.convertLater(dwg_);
    QVERIFY(write("second", 10));
    QVERIFY(finished.wait(20000));
    QCOMPARE(finished.count(), 1);
    QCOMPARE(converter.runs(), 2);
    QCOMPARE(read(finished[0][1].toMap().value("file").toString()), QByteArray("second"));
}

void TstDwgConverter::says_why_not()
{
    QVERIFY(write("FAIL"));
    ClayDwgConverter converter(command());
    converter.setOutputDir(dir_->filePath(QStringLiteral("out")));
    QSignalSpy finished(&converter, &ClayDwgConverter::finished);
    converter.convertLater(dwg_);
    QVERIFY(finished.wait(20000));
    const QString error = finished[0][1].toMap().value("error").toString();
    QVERIFY2(error.contains(QLatin1String("exit code 3")), qPrintable(error));
    QVERIFY2(error.contains(QLatin1String("no drawing")), qPrintable(error));

    ClayDwgConverter none{QString()};
    QSignalSpy refused(&none, &ClayDwgConverter::finished);
    none.convertLater(dwg_);
    QCOMPARE(refused.count(), 0);
    QVERIFY(refused.wait(20000));
    QVERIFY(refused[0][1].toMap().value("error").toString().contains(
        QLatin1String("CLAY_DWG_CONVERTER")));
}

void TstDwgConverter::gone_while_it_runs()
{
    auto converter = std::make_unique<ClayDwgConverter>(command());
    converter->setOutputDir(dir_->filePath(QStringLiteral("out")));
    QSignalSpy finished(converter.get(), &ClayDwgConverter::finished);
    converter->convertLater(dwg_);
    QTest::qWait(20);
    converter.reset();
    QCOMPARE(finished.count(), 0);
}

// What the writer says of it: nothing when it is there
QString TstDwgConverter::written(ClayDwgWriter& writer, const QString& to)
{
    // Kept by what is called back, which may come after the wait has ended
    auto said = std::make_shared<std::optional<QString>>();
    writer.write(dwg_, to, [said](const QString& why) { *said = why; });
    return QTest::qWaitFor([&] { return said->has_value(); }, 20000) ? **said
                                                                     : QStringLiteral("nothing came back");
}

void TstDwgConverter::writes_a_dwg()
{
    ClayDwgWriter writer(command());
    const QString to = dir_->filePath(QStringLiteral("Haus am See.dwg"));
    QCOMPARE(written(writer, to), QString());
    QCOMPARE(read(to), QByteArray("first"));
    QVERIFY(write("second"));
    QCOMPARE(written(writer, to), QString());
    QCOMPARE(read(to), QByteArray("second"));
    QCOMPARE(QDir(dir_->path()).entryList(QDir::Files).size(), 2);

    // The same with the arguments named
    ClayDwgWriter own(command() + QStringLiteral(" -o {out} {in}"));
    QCOMPARE(written(own, dir_->filePath(QStringLiteral("own.dwg"))), QString());
}

void TstDwgConverter::keeps_the_old_dwg_when_it_fails()
{
    ClayDwgWriter writer(command());
    const QString to = dir_->filePath(QStringLiteral("to.dwg"));
    QCOMPARE(written(writer, to), QString());
    QVERIFY(write("FAIL"));
    const QString why = written(writer, to);
    QVERIFY2(why.contains(QLatin1String("exit code 3")) && why.contains(QLatin1String("no drawing")),
             qPrintable(why));
    QCOMPARE(read(to), QByteArray("first"));
    QCOMPARE(QDir(dir_->path()).entryList(QDir::Files).size(), 2);
}

void TstDwgConverter::writes_none_without_a_converter()
{
    const QString to = dir_->filePath(QStringLiteral("to.dwg"));
    const QList<QPair<QString, QString>> wrong{
        {QString(), QStringLiteral("none is set")},
        {QStringLiteral("./dxf2dwg"), QStringLiteral("relative path")},
        {QStringLiteral("no-such-converter-at-all"), QStringLiteral("not on the PATH")},
        {command() + QStringLiteral(" \"--to={out}\" {in}"), QStringLiteral("only as an argument of its own")}};
    for (const auto& [setting, part] : wrong) {
        ClayDwgWriter writer(setting);
        const QString why = written(writer, to);
        QVERIFY2(why.contains(part) && why.contains(QLatin1String("CLAY_DWG_WRITER")), qPrintable(why));
    }
    QVERIFY(!QFile::exists(to));
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments();
    args.removeOne(QStringLiteral("-y"));
    if (args.size() == 4 && args[1] == QLatin1String("-o")) {
        QFile in(args[3]);
        if (!in.open(QIODevice::ReadOnly))
            return 2;
        const QByteArray content = in.readAll();
        QThread::msleep(200);
        if (content == "FAIL") {
            fprintf(stderr, "no drawing\n");
            return 3;
        }
        QFile out(args[2]);
        return out.open(QIODevice::WriteOnly) && out.write(content) == content.size() ? 0 : 2;
    }
    TstDwgConverter test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_dwgconverter.moc"
