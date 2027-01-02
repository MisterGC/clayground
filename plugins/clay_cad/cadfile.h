// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QQmlParserStatus>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>
#include <qqmlregistration.h>

#include <memory>
#include <vector>

// A CAD file read into the model of drawing.h, for QML (#663). It reports
// what the file holds and hands its shapes over as packed buffers; drawing
// them is the business of a view, which is why this type needs no Qt Quick.
class CadFile : public QObject, public QQmlParserStatus, public Clayground::Cad::DrawingSource
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus Clayground::Cad::DrawingSource)
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(double tolerance READ tolerance WRITE setTolerance NOTIFY toleranceChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)

    Q_PROPERTY(QString unit READ unit NOTIFY drawingChanged)
    Q_PROPERTY(double metersPerUnit READ metersPerUnit NOTIFY drawingChanged)
    Q_PROPERTY(QVector3D extentsMin READ extentsMin NOTIFY drawingChanged)
    Q_PROPERTY(QVector3D extentsMax READ extentsMax NOTIFY drawingChanged)
    Q_PROPERTY(QVector3D origin READ origin NOTIFY drawingChanged)
    Q_PROPERTY(QVector3D size READ size NOTIFY drawingChanged)
    Q_PROPERTY(QVariantList layers READ layers NOTIFY drawingChanged)
    Q_PROPERTY(int meshCount READ meshCount NOTIFY drawingChanged)
    Q_PROPERTY(int triangleCount READ triangleCount NOTIFY drawingChanged)
    Q_PROPERTY(int polylineCount READ polylineCount NOTIFY drawingChanged)
    Q_PROPERTY(int segmentCount READ segmentCount NOTIFY drawingChanged)
    Q_PROPERTY(int partCount READ partCount NOTIFY drawingChanged)
    Q_PROPERTY(int incompletePartCount READ incompletePartCount NOTIFY drawingChanged)
    Q_PROPERTY(QVariantMap unknownEntities READ unknownEntities NOTIFY drawingChanged)
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY drawingChanged)

public:
    enum Status { Null, Ready, Error, Loading };
    Q_ENUM(Status)

    explicit CadFile(QObject *parent = nullptr);
    ~CadFile() override;

    QUrl source() const { return source_; }
    void setSource(const QUrl &source);
    double tolerance() const { return tolerance_; }
    void setTolerance(double tolerance);
    Status status() const { return status_; }
    QString errorString() const { return error_; }
    double progress() const { return progress_; }

    QString unit() const { return drawing_->unitName; }
    double metersPerUnit() const { return drawing_->metersPerUnit; }
    QVector3D extentsMin() const;
    QVector3D extentsMax() const;
    QVector3D origin() const;
    QVector3D size() const;
    QVariantList layers() const;
    int meshCount() const { return drawing_->meshCount(); }
    int triangleCount() const { return drawing_->triangleCount(); }
    int polylineCount() const { return drawing_->polylineCount(); }
    int segmentCount() const { return drawing_->segmentCount(); }
    int partCount() const { return int(drawing_->parts.size()); }
    int incompletePartCount() const;
    QVariantMap unknownEntities() const;
    QStringList warnings() const { return drawing_->warnings; }

    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap part(int index) const;
    Q_INVOKABLE QVariantList parts(const QString &name = QString()) const;
    Q_INVOKABLE QVariantMap lines(const QString &layer = QString()) const;
    Q_INVOKABLE QVariantMap triangles(const QString &layer = QString()) const;

    // For a view written in C++: the whole model
    const Clayground::Cad::Drawing &drawing() const override { return *drawing_; }
    std::shared_ptr<const Clayground::Cad::Drawing> sharedDrawing() const override { return drawing_; }

    void classBegin() override {}
    void componentComplete() override;

signals:
    void sourceChanged();
    void toleranceChanged();
    void statusChanged();
    void progressChanged();
    void drawingChanged();

private:
    struct Job;
    // What is read now, and what becomes of it
    struct Reading
    {
        QString path;               // the file that is opened
        bool ready = false;         // it is one that is ready to draw
        bool converted = false;     // it is what a converter made of a DWG
        // Where it is to be kept ready to draw, if anywhere, and by what the
        // next start knows that it still holds
        QString keepAt;
        QByteArray madeFrom;
    };
    struct Read
    {
        Clayground::Cad::ReadResult result;
        QString notKept;            // why it could not be
    };

    void load();
    void loadCad();
    void loadDwg(const QString &path);
    void read(const Reading &reading);
    void readInBackground(const Reading &reading);
    static Read readNow(const Reading &reading, const Clayground::Cad::ReadOptions &options);
    QVariantMap askStore(const QString &path) const;
    void leaveJob();
    void finish(Read &&read);
    void fail(const QString &why);
    void setStatus(Status status);
    void setProgress(double progress);
    // Lists that many parts have in common, by where they lie in memory, so
    // that a long list of parts holds each once
    using Shared = QHash<const void *, QVariantMap>;
    QVariantMap describe(int index, Shared *shared) const;
    // What stands on a layer, as indices into Drawing::placed; null for no such
    // layer
    const std::vector<quint32> *on(const QString &layer) const;

private slots:
    // Of the dojo's converter, which is connected by name
    void dwgConverted(const QString &dwgPath, const QVariantMap &result);

private:

    QUrl source_;
    double tolerance_ = 0.0;
    Status status_ = Null;
    QString error_;
    double progress_ = 0.0;
    bool complete_ = false;
    std::shared_ptr<const Clayground::Cad::Drawing> drawing_;
    // By the layer it is on, and everything at the end. Made when somebody asks.
    mutable std::vector<std::vector<quint32>> placedOn_;
    std::shared_ptr<Job> job_;
    QString cadPath_;           // what source names
    QString waitsFor_;          // the .dwg a converter is at work on
    Reading reading_;
    bool given_ = false;        // the CAD file is not here, only what was made of it
    QString fileName_;          // for the log
};
