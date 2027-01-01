// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "cadbuild.h"
#include "rayindex.h"

#include <QList>
#include <QMatrix4x4>
#include <QObject>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>
#include <qqmlregistration.h>

#include <functional>
#include <memory>
#include <vector>

// One draw call of a CadView3D
class CadPiece : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("CadPieces makes them")
    Q_PROPERTY(QQuick3DGeometry *geometry READ geometry CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *instancing READ instancing CONSTANT)
    Q_PROPERTY(bool visible READ visible NOTIFY visibleChanged)

public:
    CadPiece(CadPieceData &&data, QObject *parent);
    ~CadPiece() override;

    QQuick3DGeometry *geometry() const;
    QQuick3DInstancing *instancing() const;
    bool visible() const { return visible_; }

    int shownTriangles() const { return shown_; }
    void hide(const std::vector<bool> &layers);
    // Whether it can be in the picture; what has nothing to show never is
    void setInView(bool inView);
    const CadPieceData &data() const { return data_; }

signals:
    void visibleChanged();

private:
    class Geometry;
    class Copies;
    void update();

    CadPieceData data_;
    Geometry *geometry_ = nullptr;
    Copies *copies_ = nullptr;
    int shown_ = 0;
    bool inView_ = true;
    bool visible_ = false;
};

// Everything that is drawn of the meshes of a CadFile, and what a ray meets in
// it. CadView3D has one; it is no type for an app. Positions are the drawing's.
class CadPieces : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QList<CadPiece *> pieces READ pieces NOTIFY piecesChanged)
    Q_PROPERTY(bool building READ building NOTIFY buildingChanged)
    Q_PROPERTY(int shownTriangles READ shownTriangles NOTIFY shownChanged)
    Q_PROPERTY(int cellTriangles MEMBER cellTriangles_)
    Q_PROPERTY(int mostCells MEMBER mostCells_)
    Q_PROPERTY(int copiesFrom MEMBER copiesFrom_)

public:
    explicit CadPieces(QObject *parent = nullptr);
    ~CadPieces() override;

    QList<CadPiece *> pieces() const { return pieces_; }
    bool building() const { return job_ != nullptr; }
    int shownTriangles() const;

    // From what this CadFile has read; null for nothing
    Q_INVOKABLE void build(QObject *file, double creaseAngle);
    // The layers that are not shown, by their number in the file
    Q_INVOKABLE void hide(const QVariantList &layers);
    // The line work of the others, as CadFile::lines() has it
    Q_INVOKABLE QVariantMap lines() const;

    // {} when nothing is met, else distance (in lengths of `direction`),
    // position, normal, and the numbers of the part, the piece and the layer
    Q_INVOKABLE QVariantMap cast(const QVector3D &from, const QVector3D &direction,
                                 double length) const;
    // Of the parts with this name that are shown the nearest: its number, the
    // place on the box around it that is nearest to `to`, and its middle
    Q_INVOKABLE QVariantMap named(const QString &name, const QVector3D &to) const;

    // What puts the surfaces together, in place of buildCadPieces(); for the tests
    using Builder = std::function<CadBuild(const Clayground::Cad::Drawing &, const CadBuildOptions &)>;
    void setBuilder(const Builder &builder) { builder_ = builder; }

    // Leaves out what somebody with their eyes at `eye` cannot see, who looks
    // along `ahead`: `across` and `up` are the tangents of half of what they
    // see. All three ways are of length 1.
    Q_INVOKABLE void lookFrom(const QVector3D &eye, const QVector3D &ahead, const QVector3D &above,
                              double across, double up);
    // The same for a headset whose head is there, `cm` being the length of a
    // centimetre. A head turns on until the picture is there, and there is an eye
    // on either side, so this leaves a margin around what a Quest 3 shows: 55
    // degrees to each side and 48 up and down.
    Q_INVOKABLE void lookFromHead(const QVector3D &head, const QVector3D &ahead,
                                  const QVector3D &above, double cm);
    // And shows everything again
    Q_INVOKABLE void lookFromAnywhere();

signals:
    void piecesChanged();
    void buildingChanged();
    void shownChanged();

private:
    // Shared with the thread that builds; either may be gone before the other
    struct Job;
    struct Built;

    void leaveJob();
    void take(Built &&built);
    static Built put(const Builder &builder,
                     const std::shared_ptr<const Clayground::Cad::Drawing> &drawing,
                     const CadBuildOptions &options);

    std::shared_ptr<const Clayground::Cad::Drawing> drawing_;
    std::unique_ptr<Clayground::Cad::RayIndex> rays_;
    std::vector<int> pieceOf_;
    QList<CadPiece *> pieces_;
    std::vector<bool> hidden_;
    std::shared_ptr<Job> job_;
    Builder builder_ = buildCadPieces;
    int cellTriangles_ = CadBuildOptions().cellTriangles;
    int mostCells_ = CadBuildOptions().mostCells;
    int copiesFrom_ = CadBuildOptions().copiesFrom;
};
