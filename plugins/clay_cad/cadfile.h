// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QObject>
#include <QQmlParserStatus>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>
#include <qqmlregistration.h>

// A CAD file read into the model of drawing.h, for QML (#663). It reports
// what the file holds and hands its shapes over as packed buffers; drawing
// them is the business of a view, which is why this type needs no Qt Quick.
class CadFile : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(double tolerance READ tolerance WRITE setTolerance NOTIFY toleranceChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY statusChanged)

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
    Q_PROPERTY(QVariantMap unknownEntities READ unknownEntities NOTIFY drawingChanged)
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY drawingChanged)

public:
    enum Status { Null, Ready, Error };
    Q_ENUM(Status)

    explicit CadFile(QObject *parent = nullptr);

    QUrl source() const { return source_; }
    void setSource(const QUrl &source);
    double tolerance() const { return tolerance_; }
    void setTolerance(double tolerance);
    Status status() const { return status_; }
    QString errorString() const { return error_; }

    QString unit() const { return drawing_.unitName; }
    double metersPerUnit() const { return drawing_.metersPerUnit; }
    QVector3D extentsMin() const;
    QVector3D extentsMax() const;
    QVector3D origin() const;
    QVector3D size() const;
    QVariantList layers() const;
    int meshCount() const { return int(drawing_.meshes.size()); }
    int triangleCount() const { return drawing_.triangleCount(); }
    int polylineCount() const { return int(drawing_.polylines.size()); }
    int segmentCount() const { return drawing_.segmentCount(); }
    QVariantMap unknownEntities() const;
    QStringList warnings() const { return drawing_.warnings; }

    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap lines(const QString &layer = QString()) const;
    Q_INVOKABLE QVariantMap triangles(const QString &layer = QString()) const;

    // For a view written in C++: the whole model
    const Clayground::Cad::Drawing &drawing() const { return drawing_; }

    void classBegin() override {}
    void componentComplete() override;

signals:
    void sourceChanged();
    void toleranceChanged();
    void statusChanged();
    void drawingChanged();

private:
    void load();
    QString convertedDwg(const QString &path, QString *error) const;
    int layerFilter(const QString &layer, bool *none) const;

    QUrl source_;
    double tolerance_ = 0.0;
    Status status_ = Null;
    QString error_;
    bool complete_ = false;
    Clayground::Cad::Drawing drawing_;
};
