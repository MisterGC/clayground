// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The microphone behind SpeechRecorder, and what stands in for it: a WAV file
// named in CLAY_MICROPHONE_FILE is "spoken" at its own pace, silence after its
// end, and nobody is asked. So a test, or an app on a computer where nobody
// speaks, records without a microphone.

#ifndef CLAY_SOUND_MICROPHONE_H
#define CLAY_SOUND_MICROPHONE_H

#include <QAudioFormat>
#include <QByteArray>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

namespace clay::sound {

class Microphone : public QObject
{
    Q_OBJECT
public:
    enum class Permission { Undecided, Granted, Denied };

    using QObject::QObject;

    virtual Permission permission() const = 0;
    // Asks the person; permissionAnswered() follows, maybe at once.
    virtual void ask() = 0;

    // Opens it; false with why() when it does not open.
    virtual bool open() = 0;
    // What arrived since the last call.
    virtual QByteArray read() = 0;
    // Closes it. What is still in it is lost, so read() before.
    virtual void close() = 0;

    virtual QAudioFormat format() const = 0;
    virtual QString name() const = 0;
    QString why() const { return why_; }

    // The one this process records with. A test puts its own in.
    using Maker = std::function<std::unique_ptr<Microphone>()>;
    static std::unique_ptr<Microphone> make();
    static void setMaker(Maker maker);

signals:
    void permissionAnswered();
    void arrived();
    // It closed by itself, with why()
    void lost();

protected:
    QString why_;
};

} // namespace clay::sound

#endif // CLAY_SOUND_MICROPHONE_H
