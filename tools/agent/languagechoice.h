// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <memory>
#include <optional>

class QSettings;

// The language somebody talks to the agent in (#768): one of their choice, else
// the one the scene says it has, else as spoken. What was done last counts, so a
// scene that is switched to another language takes the choice along, and only
// that: the language it begins with does not change what somebody chose.
//
// The person's choice is kept for the next start, the scene's is not.
class LanguageChoice : public QObject
{
    Q_OBJECT

public:
    // In a session the scene runs at the window and in the headset, and each can
    // be switched to another language
    enum Place { Window, Headset };

    // Kept with the Dojo's own settings, or in this folder (CLAY_STORAGE_DIR)
    explicit LanguageChoice(const QString& folder = {}, QObject* parent = nullptr);
    ~LanguageChoice() override;

    // Its code, "de"; empty for as spoken
    QString language() const;
    void choose(const QString& language);

    // Of every scene that was loaded, and then each time it is `switched` to
    // another one. After a save a scene may begin anew in its first language, and
    // nobody has switched it then. Empty for a scene that says nothing.
    void sceneSays(Place place, const QString& language, bool switched);
    // It is not looked at there any more
    void left(Place place);
    // Another scene
    void leftScene();

    // "German" for "de"
    static QString nameOf(const QString& language);

signals:
    void changed();

private:
    template <typename Change> void with(Change change);

    std::unique_ptr<QSettings> m_store;
    std::optional<QString> m_chosen;
    QMap<Place, QString> m_said;
    Place m_last = Window;
};
