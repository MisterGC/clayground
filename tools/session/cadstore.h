// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// Where a CAD file is kept ready to draw (#856), and what of it a session sends.
//
// CadFile of Clayground.Cad reads a DXF once and keeps what it has read as a file
// that is ready to draw (plugins/clay_cad/src/readyfile.h). It asks this object
// where, by name, as it asks for the converter of a DWG: the program puts it on
// the application object as "clayCadStore". Where nothing is put there, in a built
// app for instance, a CAD file is read anew each time.
//
// A dojo with a sandbox of its own keeps them in the sandbox's .clay/cad. Whoever
// joins a session has no CAD file: there these files have come with the sandbox,
// in clay-ready/, and CadFile is led to them.
class CadStore : public QObject
{
    Q_OBJECT

public:
    static constexpr const char* APP_PROPERTY = "clayCadStore";
    // Their folder in the sandbox as others get it. No sandbox has one of its own
    // by this name that would go.
    static constexpr const char* FOLDER = "clay-ready";

    explicit CadStore(QObject* parent = nullptr) : QObject(parent) {}
    ~CadStore() override;

    // The folder of a sandbox of this computer's own, and that of a sandbox that
    // came from somebody else. Empty for none.
    void keepFor(const QString& folder);
    void givenIn(const QString& folder);
    // A scene is about to be read anew, and what the last one asked for counts no
    // more - unless the new one does not load, and the last one stays
    void begin();
    void ended(bool loaded);

    // For CadFile. What to do with the CAD file `path`:
    //   {}              read it, and keep nothing
    //   {file}          it is kept there, or to be kept there
    //   {file, given}   the CAD file is not here, read this one. So it is for one that
    //                   is ready to draw and lay in the folder
    //   {error}         the CAD file is not here, and why
    Q_INVOKABLE QVariantMap ready(const QString& path, double tolerance);
    // It was read and is kept, or why it is not
    Q_INVOKABLE void settled(const QString& path, double tolerance, const QString& why);

    // One CAD file as a session sends it
    struct Kept
    {
        QString label;          // what a person knows it by
        QString source;         // the CAD file, which stays here
        QStringList names;      // what it goes by in the sandbox of the others,
        QString tail;           // and for a tolerance of its own this after that
        QString file;           // the one that is ready to draw, for the others:
                                // without what nobody needs to see it
        QString why;            // it cannot go, and why, fit for the others
        bool waits = false;     // it will, later; then changed() comes
    };
    // What the scene has asked for, and these files too, which it may ask for when
    // somebody clicks. Those that nobody has read yet are read now. One that is ready
    // to draw may be among these, as an app ships it.
    QList<Kept> kept(const QStringList& alsoThese);

    // Whether that is one that is ready to draw, or is called so
    static bool isReadyFile(const QString& path);

    // What the sandbox that came from somebody else is missing, a line each
    QStringList missing() const;
    // A line for that, and what it says again
    static QByteArray whyFile(const QString& label, const QString& why);
    static QString readWhy(const QByteArray& content);

signals:
    // A DWG that is shown without converting it again: it is to be watched all
    // the same
    void fileUsed(const QString& dwgPath);
    // One that had to be waited for is there
    void changed();

private:
    enum State { Reading, There, Failed, Unopened, Given };
    struct Used
    {
        QString path;
        double tolerance = 0;
        State state = Reading;
        QString why;
        QByteArray from;            // of which version of the file that is
    };
    static QString keyOf(const QString& path, double tolerance);
    QStringList namesOf(const QString& path) const;
    static QString tail(double tolerance);
    QString keptAt(const QString& path, double tolerance) const;
    void prepare(const QString& path);
    // Where the one for the others is, made from `file` if it is not there yet: beside
    // `keptAs`, and by `from`, which is another one after each save. Empty while that
    // goes on, or with why it does not work.
    QString forOthers(const QString& file, const QByteArray& from, const QString& keptAs, QString* why);

    QString m_folder;
    bool m_given = false;
    QHash<QString, Used> m_used;
    QHash<QString, Used> m_last;        // those of the scene that stands, while another loads
    QSet<QString> m_making;             // for the others, on another thread now
    QHash<QString, QString> m_notMade;  // and why some could not be
    QHash<QString, Used> m_prepared;    // what no scene has asked for, by path
};
