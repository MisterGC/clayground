// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ClayDwgConverter - turns a .dwg into a .dxf for the live loader (#665).
//
// Clayground reads DXF and links no DWG library: the one open reader for
// current DWG files is under the GPL. A .dwg is converted by a program the
// user installs and names in the environment variable CLAY_DWG_CONVERTER,
// LibreDWG's dwg2dxf by default in the docs. The loader reads that variable
// once, when it starts, before any sandbox is loaded - so a sandbox cannot
// name the program that is run, only the .dwg it wants to see.
//
// CadFile (Clayground.Cad) asks for a conversion when its source is a .dwg.
// It does not link this class: the loader puts the converter on the
// application object as the property "clayDwgConverter", and CadFile calls
// convert() through the meta-object system. Where nothing is put there - a
// built app, the browser, clayrender - a .dwg is not converted.
//
// The converted file lands in the sandbox's .clay/cad/, named after the .dwg
// and a hash of its full path, so two drawings of the same name from two
// folders do not overwrite each other. Its modification time is set to the
// .dwg's: a .dwg with another time - saved again, or an older copy put back -
// is converted again, an unchanged one is not.

#pragma once

#include <QDateTime>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class QProcess;

class ClayDwgConverter : public QObject
{
    Q_OBJECT

public:
    // The environment variable that names the converter, and the property of
    // the application object CadFile finds the converter by.
    static constexpr const char* SETTING = "CLAY_DWG_CONVERTER";
    static constexpr const char* APP_PROPERTY = "clayDwgConverter";
    // How long a conversion may take before it is stopped.
    static constexpr int TIMEOUT_MS = 120000;

    // `command` is the setting's value: a program, optionally with
    // arguments, split like a shell command line. An argument that is {in}
    // or {out} and nothing else stands for the input and the output; either
    // inside a longer argument is refused. Without {in}, dwg2dxf's
    // "-o {out} {in}" is appended. A program given by name is looked up in
    // the absolute entries of PATH only.
    explicit ClayDwgConverter(const QString& command, QObject* parent = nullptr);

    QString command() const { return command_; }

    // Where converted files are written; the loader sets the sandbox's
    // .clay/cad here.
    void setOutputDir(const QString& dir) { outputDir_ = dir; }
    QString outputDir() const { return outputDir_; }

    // The converted file of `dwgPath` in `outputDir` - whether it exists yet
    // or not.
    static QString outputFile(const QString& outputDir, const QString& dwgPath);

    // Converts `dwgPath` unless its converted file is current. Returns
    // {"file": <path of the .dxf>} or {"error": <why not>}, the error written
    // to be shown as it is. Runs the program and waits for it.
    Q_INVOKABLE QVariantMap convert(const QString& dwgPath);

    // The same without waiting: finished() comes with the result, at the
    // earliest from the event loop. A .dwg that is being converted already is
    // not converted twice (#855).
    Q_INVOKABLE void convertLater(const QString& dwgPath);

    // `program` in the absolute entries of PATH, empty when none has it.
    static QString findOnPath(const QString& program);

    // How often the program was started - for the tests.
    int runs() const { return runs_; }

signals:
    // A .dwg was asked for, converted or not, also one that is not there
    // yet: the loader watches it, also when it lies outside the sandbox's
    // folder.
    void fileUsed(const QString& dwgPath);
    // The program ran and wrote `dxfPath`.
    void converted(const QString& dwgPath, const QString& dxfPath);
    // What convert() would have returned, for the path convertLater() got.
    void finished(const QString& dwgPath, const QVariantMap& result);

private:
    // One run of the program: what to start and what becomes of its result
    struct Run
    {
        QString asked;          // the path as it was asked for
        QString dwg;
        QString target;
        QString partial;
        QString program;
        QString shown;          // the program's name in messages
        QStringList arguments;
        QDateTime stamp;
    };
    // True when the program has to run; else *result is the answer already.
    bool prepare(const QString& dwgPath, Run* run, QVariantMap* result);
    void start(QProcess& process, const Run& run);
    QVariantMap takeOver(QProcess& process, const Run& run);

    QString command_;
    QString outputDir_;
    int runs_ = 0;
    QSet<QString> running_;     // what convertLater() waits for
};
