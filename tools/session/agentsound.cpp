// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentsound.h"

#include <QCoreApplication>
#include <QDebug>
#include <QQmlComponent>
#include <QQmlEngine>

AgentSound::AgentSound(QObject* parent)
    : QObject(parent)
    , m_engine(std::make_unique<QQmlEngine>())
{
    // In an app for Android the modules are in the program
    m_engine->addImportPath(QStringLiteral(":/"));
    m_engine->addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    QQmlComponent component(m_engine.get(), QUrl(QStringLiteral("qrc:/claysession/AgentSound.qml")));
    m_root.reset(component.create());
    if (!m_root) {
        qCritical().noquote() << "agent: no microphone and no sound -" << component.errorString();
        return;
    }
    m_recorder = m_root->property("recorder").value<QObject*>();
    m_player = m_root->property("player").value<QObject*>();
    connect(m_recorder, SIGNAL(recordingChanged()), this, SIGNAL(changed()));
    connect(m_recorder, SIGNAL(recorded(QByteArray)), this, SLOT(onRecorded(QByteArray)));
    connect(m_recorder, SIGNAL(failed(QString)), this, SIGNAL(failed(QString)));
    connect(m_player, SIGNAL(finished(bool)), this, SLOT(onFinished(bool)));
}

AgentSound::~AgentSound()
{
    if (m_player)
        m_player->disconnect(this);
    if (m_recorder)
        m_recorder->disconnect(this);
}

bool AgentSound::record()
{
    if (!m_recorder) {
        emit failed(QStringLiteral("Clayground.Sound did not load"));
        return false;
    }
    const bool asks = m_recorder->property("permission").toString() == QLatin1String("undecided");
    bool opened = false;
    QMetaObject::invokeMethod(m_recorder, "start", Q_RETURN_ARG(bool, opened));
    if (!opened && asks)
        emit failed(QStringLiteral("the system asks first whether the microphone may be used. Hold it again after that"));
    return opened;
}

void AgentSound::finish()
{
    if (m_recorder)
        QMetaObject::invokeMethod(m_recorder, "stop");
}

void AgentSound::cancel()
{
    if (m_recorder)
        QMetaObject::invokeMethod(m_recorder, "cancel");
}

bool AgentSound::recording() const
{
    return m_recorder && m_recorder->property("recording").toBool();
}

void AgentSound::onRecorded(const QByteArray& wav)
{
    emit recorded(wav, m_recorder->property("peak").toReal());
}

void AgentSound::play(const QByteArray& wav)
{
    if (!m_player)
        return;
    if (playing()) {
        m_waiting.enqueue(wav);
        return;
    }
    QMetaObject::invokeMethod(m_player, "play", Q_ARG(QByteArray, wav));
    emit changed();
}

void AgentSound::hush()
{
    // Before the stop, whose end would play the next one
    m_waiting.clear();
    if (m_player)
        QMetaObject::invokeMethod(m_player, "stop");
}

bool AgentSound::playing() const
{
    return m_player && m_player->property("playing").toBool();
}

void AgentSound::setQuiet(bool quiet)
{
    m_quiet = quiet;
    if (m_player)
        m_player->setProperty("volume", m_quiet ? 0.0 : m_volume);
}

void AgentSound::setPlace(qreal pan, qreal volume)
{
    m_volume = volume;
    if (m_player)
        m_player->setProperty("pan", pan);
    setQuiet(m_quiet);
}

void AgentSound::onFinished(bool)
{
    const QString error = m_player->property("error").toString();
    if (!error.isEmpty()) {
        m_waiting.clear();
        emit failed(QStringLiteral("the answer could not be played: %1").arg(error));
    }
    if (!m_waiting.isEmpty())
        QMetaObject::invokeMethod(m_player, "play", Q_ARG(QByteArray, m_waiting.dequeue()));
    emit changed();
}
