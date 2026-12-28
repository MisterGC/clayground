// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "languagechoice.h"
#include "speechservice.h"

#include <QDebug>
#include <QDir>
#include <QLocale>
#include <QSettings>

namespace {
const auto kKey = QStringLiteral("agent/language");
const auto kAsSpoken = QStringLiteral("as-spoken");
} // namespace

LanguageChoice::LanguageChoice(const QString& folder, QObject* parent)
    : QObject(parent)
    , m_store(folder.isEmpty()
                  ? std::make_unique<QSettings>(QStringLiteral("Clayground"), QStringLiteral("LiveLoader"))
                  : std::make_unique<QSettings>(QDir(folder).filePath(QStringLiteral("agent.ini")), QSettings::IniFormat))
{
    const QString kept = m_store->value(kKey).toString();
    if (kept == kAsSpoken)
        m_chosen = QString();
    else if (const QString code = SpeechService::languageCode(kept); !code.isEmpty())
        m_chosen = code;
}

LanguageChoice::~LanguageChoice() = default;

QString LanguageChoice::language() const
{
    return m_chosen ? *m_chosen : m_said.value(m_last);
}

template <typename Change>
void LanguageChoice::with(Change change)
{
    const QString before = language();
    change();
    if (language() != before)
        emit changed();
}

void LanguageChoice::choose(const QString& language)
{
    with([&] {
        m_chosen = language;
        m_store->setValue(kKey, language.isEmpty() ? kAsSpoken : language);
    });
}

void LanguageChoice::sceneSays(Place place, const QString& said, bool switched)
{
    const QString code = SpeechService::languageCode(said);
    if (code.isEmpty() && !said.isEmpty())
        qWarning().noquote() << "agent: the scene's language" << said << "is none that is known, such as \"de\" or \"en\"";
    with([&] {
        m_said[place] = code;
        // The headset's is what they look at
        if (!switched && place == Window && m_said.contains(Headset))
            return;
        m_last = place;
        if (!switched || code.isEmpty() || !m_chosen)
            return;
        m_chosen.reset();
        m_store->remove(kKey);
    });
}

void LanguageChoice::left(Place place)
{
    with([&] {
        m_said.remove(place);
        if (m_last == place)
            m_last = place == Window ? Headset : Window;
    });
}

void LanguageChoice::leftScene()
{
    with([&] {
        m_said.clear();
        m_last = Window;
    });
}

QString LanguageChoice::nameOf(const QString& language)
{
    const auto known = QLocale::codeToLanguage(language);
    return known == QLocale::AnyLanguage ? language : QLocale::languageToString(known);
}
