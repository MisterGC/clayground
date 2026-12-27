// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "notetalk.h"

#include <QVariantList>
#include <cmath>

namespace {
// As far as a person can be shown (examples/xr-meet/poses.js)
constexpr double kFarthest = 1e6;

bool turnsText(char16_t c)
{
    return c == 0x061c || c == 0x200e || c == 0x200f || (c >= 0x202a && c <= 0x202e)
        || (c >= 0x2066 && c <= 0x2069);
}

std::optional<QVariantList> three(const QVariant& from)
{
    const QVariantList all = from.toList();
    if (all.size() != 3)
        return {};
    QVariantList out;
    for (const QVariant& one : all) {
        bool number = false;
        const double value = one.toDouble(&number);
        if (!number || one.typeId() == QMetaType::QString || !std::isfinite(value) || std::abs(value) > kFarthest)
            return {};
        out << value;
    }
    return out;
}

bool isNothing(const QVariantList& v)
{
    return v[0].toDouble() == 0 && v[1].toDouble() == 0 && v[2].toDouble() == 0;
}

int idIn(const QVariantMap& from)
{
    const double id = from.value("id").toDouble();
    return id >= 1 && id <= 2e9 && id == std::floor(id) ? int(id) : 0;
}
} // namespace

namespace NoteTalk {

QString words(const QString& text, int most)
{
    QString out;
    // A long one is not read to its end
    const qsizetype end = qMin<qsizetype>(text.size(), 4 * most);
    for (qsizetype i = 0; i < end && out.size() < most; ++i) {
        const QChar c = text[i];
        if (c.isHighSurrogate()) {
            if (i + 1 < end && text[i + 1].isLowSurrogate() && out.size() + 2 <= most) {
                out += c;
                out += text[++i];
            }
            continue;
        }
        if (c.isLowSurrogate() || turnsText(c.unicode()))
            continue;
        const auto kind = c.category();
        const bool space = c.isSpace() || kind == QChar::Other_Control;
        if (space && (out.isEmpty() || out.back() == u' '))
            continue;
        out += space ? QChar(u' ') : c;
    }
    return out.trimmed();
}

std::optional<QVariantMap> note(const QVariant& from)
{
    const QVariantMap map = from.toMap();
    const int id = idIn(map);
    const QString text = words(map.value("text").toString(), kMostLetters);
    const auto position = three(map.value("position"));
    const auto normal = three(map.value("normal"));
    if (!id || text.isEmpty() || !position)
        return {};
    return QVariantMap{{"id", id}, {"text", text}, {"position", *position},
                       {"normal", normal && !isNothing(*normal) ? *normal : QVariantList{0., 1., 0.}},
                       {"object", words(map.value("object").toString(), kMostName)},
                       {"written", words(map.value("written").toString(), 40)},
                       {"by", words(map.value("by").toString(), 40)},
                       {"changedBy", words(map.value("changedBy").toString(), 40)}};
}

std::optional<QVariantMap> request(const QVariantMap& from)
{
    const QString what = from.value("note").toString();
    QVariantMap out{{"note", what}};
    if (what == QLatin1String("add") || what == QLatin1String("change")) {
        const QString text = words(from.value("text").toString(), kMostLetters);
        if (text.isEmpty())
            return {};
        out.insert("text", text);
    }
    if (what == QLatin1String("add")) {
        const auto position = three(from.value("position"));
        const auto normal = three(from.value("normal"));
        if (!position || !normal || isNothing(*normal))
            return {};
        out.insert("position", *position);
        out.insert("normal", *normal);
        out.insert("object", words(from.value("object").toString(), kMostName));
        return out;
    }
    if (what == QLatin1String("change") || what == QLatin1String("remove")) {
        const int id = idIn(from);
        if (!id)
            return {};
        out.insert("id", id);
        return out;
    }
    if (what == QLatin1String("none"))
        return out;
    return {};
}

bool Budget::take(double cost)
{
    if (m_since.isValid())
        pass(double(m_since.restart()) / 1000);
    else
        m_since.start();
    if (m_left < cost)
        return false;
    m_left -= cost;
    return true;
}

} // namespace NoteTalk
