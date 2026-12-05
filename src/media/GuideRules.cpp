#include <QDateTime>
#include <QJsonDocument>
#include <QSet>
#include <QTimeZone>
#include <algorithm>
#include <cmath>
#include "GuideFeeds.h"
#include "GuideRules.h"
#include "home/ComponentSchema.h"

bool reject(QString* error, const QString& message);
bool validateRuleLeaf(const QVariantMap& value, const QString& op);

namespace
{
bool
keys(const QVariantMap& v, const QSet<QString>& allowed);
bool
integer(const QVariant& v, qint64 low, qint64 high);
bool
text(const QVariant& v, int limit, bool empty = false);
bool
isValidText(const QString& s, bool empty, int limit);
bool
validateCompoundRule(const QVariantMap& v, int depth, int& count);
using ::reject;

bool
keys(const QVariantMap& v, const QSet<QString>& allowed)
{
    for (auto it = v.cbegin(); it != v.cend(); ++it)
        if (!allowed.contains(it.key()))
            return false;
    return true;
}
[[maybe_unused]] bool
integer(const QVariant& v, qint64 low, qint64 high)
{
    const auto type = v.typeId();
    if (type != QMetaType::Int && type != QMetaType::LongLong && type != QMetaType::UInt &&
        type != QMetaType::ULongLong && type != QMetaType::Double)
        return false;
    bool ok = false;
    const double number = v.toDouble(&ok);
    return ok && std::isfinite(number) && std::floor(number) == number && number >= static_cast<double>(low) && number <= static_cast<double>(high);
}
[[maybe_unused]] bool
text(const QVariant& v, int limit, bool empty)
{
    if (v.typeId() != QMetaType::QString)
        return false;
    const auto s = v.toString();
    if (!isValidText(s, empty, limit))
        return false;
    for (const auto c : s)
        if (c.unicode() < 32)
            return false;
    return true;
}

[[maybe_unused]] bool
isValidText(const QString& s, bool empty, int limit)
{
    return !((!empty && s.trimmed().isEmpty()) || s.size() > limit);
}
[[maybe_unused]] bool
numericField(const QString& field)
{
    return QStringList{"year", "rating", "playcount", "duration", "season", "episode"}.contains(field);
}
[[maybe_unused]] bool
validRule(const QVariantMap& v, int depth, int& count)
{
    if (depth > 8 || ++count > 128 || v.isEmpty())
        return false;
    const auto op = v.value("op").toString();
    if (op == "all" || op == "any" || op == "not")
        return validateCompoundRule(v, depth, count);
    return validateRuleLeaf(v, op);
}

[[maybe_unused]] bool
validateCompoundRule(const QVariantMap& v, int depth, int& count)
{
    if (!keys(v, {"op", "rules"}) || v.value("rules").metaType().id() != QMetaType::QVariantList)
        return false;
    const auto children = v.value("rules").toList();
    if (children.isEmpty() || children.size() > 32)
        return false;
    const auto op = v.value("op").toString();
    if (op == "not" && children.size() != 1)
        return false;
    for (const auto& child : children)
        if (child.metaType().id() != QMetaType::QVariantMap || !validRule(child.toMap(), depth + 1, count))
            return false;
    return true;
}

} // namespace

bool
validateScheduleBlock(const QVariantMap& b, QString* error);
bool
scheduleBlocksOverlap(const QVariantMap& bi, const QVariantMap& bj, const QSet<int>& daysSetI,
                      const QSet<int>& daysSetJ, QString* error);
bool validateScheduleBlockFields(const QVariantMap& b, QString* error);
bool validateScheduleBlockDays(const QVariantMap& b, QString* error);
bool validateScheduleBlockDates(const QVariantMap& b, QString* error);
bool validateRuleLeafValue(const QVariant& value, bool numeric, const QString& op);
bool validateRuleLeafComparison(const QVariant& value, bool numeric, const QString& op);
bool validateLocalChannelCore(const QVariantMap& v, QString* error);
bool validateLocalChannelOptions(const QVariantMap& v, QString* error);

bool GuideRules::validateChannelScheduleBlocks(const QVariantList& blocks, QString* error)
{
    if (blocks.size() > 32)
        return reject(error, "Choose at most 32 calendar blocks.");
    QList<QVariantMap> parsed;
    for (const auto& block : blocks)
    {
        if (!validateScheduleBlock(block.toMap(), error))
            return false;
        parsed.append(block.toMap());
    }
    for (int i = 0; i < parsed.size(); ++i)
    {
        const auto bi = parsed[i];
        const auto daysI = bi.value("days").toList();
        QSet<int> daysSetI;
        for (const auto& day : daysI)
            daysSetI.insert(day.toInt());
        for (int j = 0; j < i; ++j)
        {
            const auto bj = parsed[j];
            QSet<int> daysSetJ;
            for (const auto& day : bj.value("days").toList())
                daysSetJ.insert(day.toInt());
            if (scheduleBlocksOverlap(bi, bj, daysSetI, daysSetJ, error))
                return false;
        }
    }
    return true;
}

bool
validateScheduleBlock(const QVariantMap& b, QString* error)
{
    if (!validateScheduleBlockFields(b, error))
        return false;
    if (!validateScheduleBlockDays(b, error))
        return false;
    if (!validateScheduleBlockDates(b, error))
        return false;
    return true;
}

bool
validateScheduleBlockFields(const QVariantMap& b, QString* error)
{
    if (!keys(b, {"name", "days", "startMinute", "endMinute", "fromDate", "toDate", "rule"}) ||
        !text(b.value("name"), 80) || !integer(b.value("startMinute"), 0, 1439) ||
        !integer(b.value("endMinute"), 1, 1440) ||
        b.value("startMinute").toInt() >= b.value("endMinute").toInt() ||
        b.value("days").typeId() != QMetaType::QVariantList || b.value("days").toList().isEmpty() ||
        b.value("days").toList().size() > 7 || b.value("rule").metaType().id() != QMetaType::QVariantMap ||
        ComponentSchema::guideRule(b.value("rule").toMap()).isEmpty())
        return reject(error, "Calendar blocks need a name, weekdays, increasing times and matching rules.");
    return true;
}

bool
validateScheduleBlockDays(const QVariantMap& b, QString* error)
{
    QSet<int> days;
    for (const auto& day : b.value("days").toList())
    {
        if (!integer(day, 1, 7) || days.contains(day.toInt()))
            return reject(error, "Choose unique weekdays, Monday 1 through Sunday 7.");
        days.insert(day.toInt());
    }
    return true;
}

bool
validateScheduleBlockDates(const QVariantMap& b, QString* error)
{
    for (const auto& key : QStringList{"fromDate", "toDate"})
        if (b.contains(key) &&
            (!text(b.value(key), 10) ||
             QDate::fromString(b.value(key).toString(), Qt::ISODate).toString(Qt::ISODate) !=
                 b.value(key).toString()))
            return reject(error, "Use calendar dates in YYYY-MM-DD form.");
    if (b.contains("fromDate") && b.contains("toDate") &&
        b.value("fromDate").toString() > b.value("toDate").toString())
        return reject(error, "The last calendar date precedes the first.");
    return true;
}

bool
scheduleBlocksOverlap(const QVariantMap& bi, const QVariantMap& bj, const QSet<int>& daysSetI,
                      const QSet<int>& daysSetJ, QString* error)
{
    Q_UNUSED(daysSetI);
    bool shared = false;
    for (const auto& day : bi.value("days").toList())
        if (daysSetJ.contains(day.toInt()))
            shared = true;
    if (shared && bi.value("startMinute").toInt() < bj.value("endMinute").toInt() &&
        bi.value("endMinute").toInt() > bj.value("startMinute").toInt() &&
        bi.value("fromDate", "0001-01-01").toString() <=
            bj.value("toDate", "9999-12-31").toString() &&
        bj.value("fromDate", "0001-01-01").toString() <= bi.value("toDate", "9999-12-31").toString())
    {
        reject(error, "Calendar blocks overlap. Choose different times, days or dates.");
        return true;
    }
    return false;
}

[[maybe_unused]] bool
validateRuleLeaf(const QVariantMap& v, const QString& op)
{
    if (!keys(v, {"field", "op", "value"}) || !text(v.value("field"), 32) || !text(v.value("op"), 32))
        return false;
    const auto field = v.value("field").toString();
    if (!QStringList{"mediaType",
                     "title",
                     "showtitle",
                     "studio",
                     "network",
                     "genre",
                     "tag",
                     "year",
                     "rating",
                     "playcount",
                     "duration",
                     "language",
                     "actor",
                     "director",
                     "source",
                     "path",
                     "season",
                     "episode"}
             .contains(field))
        return false;
    if (op == "missing" || op == "present")
        return !v.contains("value");
    if (!v.contains("value"))
        return false;
    if (!validateRuleLeafValue(v.value("value"), numericField(field), op))
        return false;
    return true;
}

[[maybe_unused]] bool
validateRuleLeafValue(const QVariant& value, bool numeric, const QString& op)
{
    if (op == "one-of" || op == "in-range")
        return GuideRules::validateRuleList(value, numeric, op);
    const auto scalar = GuideRules::validateScalar(value, numeric);
    if (!scalar)
        return false;
    return validateRuleLeafComparison(value, numeric, op);
}

[[maybe_unused]] bool
validateRuleLeafComparison(const QVariant& value, bool numeric, const QString& op)
{
    Q_UNUSED(value);
    if (op == "is" || op == "is-not")
        return true;
    if (numeric)
        return op == "before" || op == "after";
    return op == "contains" || op == "does-not-contain" || op == "starts-with";
}

[[maybe_unused]] bool
GuideRules::validateRuleList(const QVariant& value, bool numeric, const QString& op)
{
    if (value.metaType().id() != QMetaType::QVariantList)
        return false;
    const auto values = value.toList();
    if (values.isEmpty() || values.size() > 32 || (op == "in-range" && (!numeric || values.size() != 2)))
        return false;
    for (const auto& v : values)
        if (!validateScalar(v, numeric))
            return false;
    return op != "in-range" || values[0].toDouble() <= values[1].toDouble();
}

[[maybe_unused]] bool
GuideRules::validateScalar(const QVariant& item, bool numeric)
{
    if (!numeric)
        return text(item, 256);
    const auto type = item.metaType().id();
    if (type == QMetaType::Bool || type == QMetaType::QString)
        return false;
    bool ok = false;
    const auto n = item.toDouble(&ok);
    return ok && std::isfinite(n) && n >= 0 && n <= 10000000;
}

bool
validateNumericMatch(const QVariant& actual, const QVariant& expected, const QString& op)
{
    bool ok = false;
    const auto n = actual.toDouble(&ok);
    if (!ok || !std::isfinite(n))
        return false;
    if (op == "is")
        return n == expected.toDouble();
    if (op == "is-not")
        return n != expected.toDouble();
    if (op == "before")
        return n < expected.toDouble();
    if (op == "after")
        return n > expected.toDouble();
    if (op == "in-range")
    {
        const auto range = expected.toList();
        return n >= range[0].toDouble() && n <= range[1].toDouble();
    }
    if (op == "one-of")
    {
        for (const auto& v : expected.toList())
            if (n == v.toDouble())
                return true;
        return false;
    }
    return false;
}

bool
validateStringMatch(const QStringList& values, const QString& target, const QString& op)
{
    bool found = false;
    for (const auto& value : values)
    {
        if (op == "is" || op == "is-not")
            found |= value.compare(target, Qt::CaseInsensitive) == 0;
        else if (op == "contains" || op == "does-not-contain")
            found |= value.contains(target, Qt::CaseInsensitive);
        else if (op == "starts-with")
            found |= value.startsWith(target, Qt::CaseInsensitive);
        else if (op == "one-of")
            for (const auto& v : target.split(','))
                found |= value.compare(v.trimmed(), Qt::CaseInsensitive) == 0;
    }
    return op == "is-not" || op == "does-not-contain" ? !found : found;
}

bool
reject(QString* error, const QString& message)
{
    if (error)
        *error = message;
    return false;
}

QVariantMap
ComponentSchema::guideOptions(const QVariantMap& value, QString* error)
{
    if (!validateGuideOptionsBasics(value, error))
        return {};
    QVariantMap presentation;
    if (!validateGuideOverlayPresentation(value, presentation, error))
        return {};
    if (!validateGuideToolbar(value, error))
        return {};
    if (!validateGuideSources(value, error))
        return {};
    if (error)
        error->clear();
    return value;
}

bool
ComponentSchema::validateGuideOptionsBasics(const QVariantMap& value, QString* error)
{
    if (!keys(value,
              {"rows",
               "minutes",
               "channelWidth",
               "labelSize",
               "gap",
               "radius",
               "sourceBadges",
               "labels",
               "toolbar",
               "toolbarAliases",
               "sources",
               "surface",
               "overlayWidth",
               "overlayHeight",
               "overlayRows",
               "overlayPosition"}) ||
        !integer(value.value("rows"), 3, 12) || !integer(value.value("minutes"), 30, 240) ||
        !integer(value.value("channelWidth"), 120, 400) || !integer(value.value("labelSize"), 14, 40) ||
        !integer(value.value("gap"), 0, 32) || !integer(value.value("radius"), 0, 60) ||
        value.value("sourceBadges").metaType().id() != QMetaType::Bool ||
        value.value("labels").metaType().id() != QMetaType::Bool ||
        value.value("toolbar").metaType().id() != QMetaType::QVariantList ||
        value.value("sources").metaType().id() != QMetaType::QVariantList)
        return reject(error, "Invalid guide appearance and controls.");
    return true;
}

bool
ComponentSchema::validateGuideOverlayPresentation(const QVariantMap& value, QVariantMap& presentation,
                                                  QString* error)
{
    const QMap<QString, QString> overlayKeys{{"surface", "guideSurface"},
                                             {"overlayWidth", "guideOverlayWidth"},
                                             {"overlayHeight", "guideOverlayHeight"},
                                             {"overlayRows", "guideOverlayRows"},
                                             {"overlayPosition", "guideOverlayPosition"}};
    for (auto it = overlayKeys.cbegin(); it != overlayKeys.cend(); ++it)
        if (value.contains(it.key()))
            presentation[it.value()] = value.value(it.key());
    if (!ComponentSchema::validPresentation(presentation, true))
        return reject(error, "Invalid guide overlay presentation.");
    return true;
}

bool
ComponentSchema::validateGuideToolbar(const QVariantMap& value, QString* error)
{
    QSet<QString> seen;
    for (const auto& v : value.value("toolbar").toList())
    {
        const auto item = v.toMap();
        const auto id = item.value("id").toString();
        if (!keys(item, {"id", "label"}) ||
            !QStringList{"now", "manage", "browse", "close"}.contains(id) || seen.contains(id) ||
            !text(item.value("label"), 60))
            return reject(error, "Invalid guide toolbar.");
        seen.insert(id);
    }
    if (!seen.contains("now") || !seen.contains("manage") || !seen.contains("close"))
        return reject(error, "Keep guide recovery and creation controls reachable.");
    if (value.contains("toolbarAliases") &&
        (value.value("toolbarAliases").metaType().id() != QMetaType::QVariantMap ||
         value.value("toolbarAliases").toMap() != QVariantMap{{"add", "manage"}, {"sources", "manage"}}))
        return reject(error, "Invalid Guide toolbar aliases.");
    return true;
}

bool
ComponentSchema::validateGuideSources(const QVariantMap& value, QString* error)
{
    QSet<QString> seen;
    const auto sources = value.value("sources").toList();
    if (sources.size() > 32)
        return reject(error, "Too many guide service destinations.");
    for (const auto& v : sources)
    {
        const auto item = v.toMap();
        const auto id = item.value("id").toString();
        const auto launch = item.value("action").toMap();
        const bool pvr = QStringList{"kodi-pvr", "guide-feed"}.contains(item.value("kind").toString());
        if (!keys(item, {"id", "name", "description", "action", "kind"}) || !ComponentSchema::safeId(id) || seen.contains(id) ||
            !text(item.value("name"), 80) || !text(item.value("description"), 256) ||
            (pvr ? item.contains("action")
                 : (!QStringList{"launch-app", "open-url", "settings"}.contains(launch.value("type").toString()) ||
                    item.contains("kind"))))
            return reject(error, "Invalid guide service destination.");
        seen.insert(id);
    }
    return true;
}
QVariantMap
ComponentSchema::guideRule(const QVariantMap& value, QString* error)
{
    int count = 0;
    if (QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact).size() > 65536 || !validRule(value, 0, count))
    {
        reject(error, "Invalid guide rule. Use known fields/operators, at most 128 rules and eight nested levels.");
        return {};
    }
    if (error)
        error->clear();
    return value;
}
QVariantMap
ComponentSchema::guideChannel(const QVariantMap& v, QString* error)
{
    if (!GuideRules::validateChannelSize(v, error))
        return {};
    if (!GuideRules::validateChannelDescription(v, error))
        return {};
    if (!GuideRules::validateChannelContent(v, error))
        return {};
    if (error)
        error->clear();
    return v;
}

bool
GuideRules::validateChannelContent(const QVariantMap& v, QString* error)
{
    if (v.contains("schedule") && !validateChannelSchedule(v, error))
        return false;
    if (!validateChannelBasics(v, error))
        return false;
    if (!validateChannelOwner(v, error))
        return false;
    if (!validateChannelTiming(v, error))
        return false;
    if (v.value("owner") != "guide-feed" && v.value("owner") != "kodi-pvr" &&
        !validateLocalChannel(v, error))
        return false;
    return true;
}

bool
GuideRules::validateChannelSize(const QVariantMap& v, QString* error)
{
    if (QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact).size() > 131072)
        return reject(error, "Channel definitions must fit within 128 KiB.");
    return true;
}

bool
GuideRules::validateChannelDescription(const QVariantMap& v, QString* error)
{
    if (v.contains("description") && !text(v.value("description"), 512, true))
        return reject(error, "Use a plain-text channel description of at most 512 characters.");
    return true;
}

bool
GuideRules::matchesChannel(const QVariantMap& definition, const QVariantMap& metadata)
{
    if (definition.contains("mediaKinds") &&
        !definition.value("mediaKinds").toList().contains(metadata.value("mediaType")))
        return false;
    // Missing, malformed or unknown watch state is never treated as unwatched.
    if (definition.value("sequence") == "next-unwatched" && !integer(metadata.value("playcount"), 0, 0))
        return false;
    if (matches(definition.value("rule").toMap(), metadata))
        return true;
    const auto schedule = definition.value("schedule").toMap();
    for (const auto& key : QStringList{"fillerRule", "bumperRule"})
        if (schedule.contains(key) && matches(schedule.value(key).toMap(), metadata))
            return true;
    for (const auto& block : schedule.value("blocks").toList())
        if (matches(block.toMap().value("rule").toMap(), metadata))
            return true;
    return false;
}

QVariantMap
GuideRules::calendarWindow(const QVariantMap& definition, qint64 utc)
{
    const auto zone = QTimeZone(definition.value("timezone").toString().toUtf8());
    const auto local = QDateTime::fromSecsSinceEpoch(utc, zone);
    QVariantMap rule = definition.value("rule").toMap();
    const auto blocks = definition.value("schedule").toMap().value("blocks").toList();
    // Cooldowns/filler alone do not create a calendar cut at midnight.
    if (blocks.isEmpty())
        return {{"rule", rule}, {"nextUtc", utc + 86400}};
    const auto date = local.date().toString(Qt::ISODate);
    const int minute = local.time().hour() * 60 + local.time().minute();
    for (const auto& v : blocks)
    {
        const auto b = v.toMap();
        if (b.value("days").toList().contains(local.date().dayOfWeek()) &&
            date >= b.value("fromDate", "0001-01-01").toString() &&
            date <= b.value("toDate", "9999-12-31").toString() && minute >= b.value("startMinute").toInt() &&
            minute < b.value("endMinute").toInt())
            rule = b.value("rule").toMap();
    }
    // Civil-minute arithmetic is valid until the next offset transition.
    // Splitting there handles spring gaps and both fall folds without choosing
    // an ambiguous local QDateTime or walking every minute of every slot.
    qint64 next = utc + (1440 - minute) * 60 - local.time().second();
    for (const auto& v : blocks)
    {
        const auto b = v.toMap();
        for (const auto& key : QStringList{"startMinute", "endMinute"})
        {
            const auto m = b.value(key).toInt();
            if (m > minute)
                next = std::min(next, utc + (m - minute) * 60 - local.time().second());
        }
    }
    const auto transition = zone.nextTransition(QDateTime::fromSecsSinceEpoch(utc, QTimeZone::utc()));
    if (transition.atUtc.isValid() && transition.atUtc.toSecsSinceEpoch() > utc)
        next = std::min(next, transition.atUtc.toSecsSinceEpoch());
    return {{"rule", rule}, {"nextUtc", next}};
}

bool
matchCompoundRule(const QVariantMap& rule, const QVariantMap& metadata);

bool
GuideRules::matches(const QVariantMap& rule, const QVariantMap& metadata)
{
    const auto op = rule.value("op").toString();
    if (op == "all" || op == "any" || op == "not")
        return matchCompoundRule(rule, metadata);
    const auto field = rule.value("field").toString();
    const auto actual = metadata.value(field);
    const bool absent =
        !actual.isValid() || actual.isNull() || (actual.toString().isEmpty() && actual.toList().isEmpty());
    if (op == "missing")
        return absent;
    if (op == "present")
        return !absent;
    if (absent)
        return false;
    const auto expected = rule.value("value");
    if (numericField(field))
        return validateNumericMatch(actual, expected, op);
    QStringList values;
    if (actual.metaType().id() == QMetaType::QStringList)
        values = actual.toStringList();
    else if (actual.metaType().id() == QMetaType::QVariantList)
        for (const auto& v : actual.toList())
            values.append(v.toString());
    else
        values.append(actual.toString());
    return validateStringMatch(values, expected.toString(), op);
}

bool
matchCompoundRule(const QVariantMap& rule, const QVariantMap& metadata)
{
    const auto children = rule.value("rules").toList();
    if (children.isEmpty())
        return false;
    const auto op = rule.value("op").toString();
    if (op == "not")
        return !GuideRules::matches(children.first().toMap(), metadata);
    bool anyMatch = false;
    for (const auto& child : children)
    {
        const bool match = GuideRules::matches(child.toMap(), metadata);
        if (op == "all" && !match)
            return false;
        if (op == "any" && match)
            anyMatch = true;
    }
    return op == "all" || anyMatch;
}

bool
GuideRules::validateScheduleRules(const QVariantMap& policy, QString* error)
{
    for (const auto& key : QStringList{"fillerRule", "bumperRule"})
        if (policy.contains(key) && (policy.value(key).metaType().id() != QMetaType::QVariantMap ||
                                     ComponentSchema::guideRule(policy.value(key).toMap()).isEmpty()))
            return reject(error, "Choose valid filler and bumper rules.");
    return true;
}


bool
GuideRules::validateSchedulePolicy(const QVariantMap& policy, QString* error)
{
    if (!keys(policy, {"blocks", "cooldownSeconds", "fillerRule", "bumperRule"}) ||
        (policy.contains("cooldownSeconds") && !integer(policy.value("cooldownSeconds"), 0, 7 * 86400)) ||
        (policy.contains("blocks") && policy.value("blocks").typeId() != QMetaType::QVariantList))
        return reject(error, "Invalid bounded channel scheduling policy.");
    return true;
}

bool
GuideRules::validateChannelSchedule(const QVariantMap& v, QString* error)
{
    if (v.value("schedule").typeId() != QMetaType::QVariantMap)
        return reject(error, "Invalid bounded channel scheduling policy.");
    const auto policy = v.value("schedule").toMap();
    if (!validateSchedulePolicy(policy, error))
        return false;
    if (!validateScheduleRules(policy, error))
        return false;
    if (!policy.contains("blocks"))
        return true;
    if (!validateChannelScheduleBlocks(policy.value("blocks").toList(), error))
        return false;
    return true;
}

bool
GuideRules::validateChannelGroups(const QVariantMap& v, QString* error)
{
    if (v.value("groups").metaType().id() != QMetaType::QVariantList || v.value("groups").toList().size() > 32)
        return reject(error, "Choose at most 32 channel groups.");
    QSet<QString> groups;
    for (const auto& group : v.value("groups").toList())
    {
        if (!text(group, 80) || group.toString() != group.toString().trimmed() || group.toString().contains(',') ||
            groups.contains(group.toString().toCaseFolded()))
            return reject(error, "Use unique group names of at most 80 characters without commas.");
        groups.insert(group.toString().toCaseFolded());
    }
    return true;
}

bool
GuideRules::validateGuideFeedOwner(const QVariantMap& v, QString* error)
{
    const auto source = v.value("source").toMap();
    if (!keys(v,
              {"schemaVersion",
               "id",
               "name",
               "number",
               "description",
               "groups",
               "logo",
               "presentation",
               "owner",
               "source",
               "sourceAvailable",
               "sourceEnabled",
               "refreshedUtc"}) ||
        !integer(v.value("schemaVersion"), 1, 1) || !ComponentSchema::safeId(v.value("id").toString()) ||
        !text(v.value("name"), 160) || !integer(v.value("number"), 1, 99999) ||
        !keys(source, {"instance", "stationId", "epgId", "url", "number"}) ||
        !ComponentSchema::safeId(source.value("instance").toString()) || !text(source.value("stationId"), 160) ||
        !text(source.value("epgId"), 160, true) || !GuideFeeds::streamUrl(source.value("url").toString()) ||
        !integer(source.value("number"), 1, 99999) ||
        v.value("id") !=
            GuideFeeds::identity(source.value("instance").toString(), source.value("stationId").toString()) ||
        v.value("sourceAvailable").metaType().id() != QMetaType::Bool ||
        !integer(v.value("refreshedUtc"), 0, 253402214400LL))
        return reject(error, "Invalid stream station identity or URL. Credentials and player options are refused.");
    if (error)
        error->clear();
    return true;
}

bool
GuideRules::validateKodiPvrOwner(const QVariantMap& v, QString* error)
{
    const auto source = v.value("source").toMap();
    if (!keys(v,
              {"schemaVersion",
               "id",
               "name",
               "number",
               "description",
               "groups",
               "logo",
               "presentation",
               "owner",
               "source",
               "sourceAvailable",
               "sourceEnabled",
               "refreshedUtc"}) ||
        !integer(v.value("schemaVersion"), 1, 1) || !ComponentSchema::safeId(v.value("id").toString()) ||
        !text(v.value("name"), 160) || !integer(v.value("number"), 1, 99999) ||
        !keys(source, {"instance", "channelId", "clientId", "uniqueId", "number"}) ||
        !ComponentSchema::safeId(source.value("instance").toString()) || !integer(source.value("channelId"), 1, 2147483647) ||
        !integer(source.value("clientId"), -2147483648LL, 2147483647) ||
        !integer(source.value("uniqueId"), -2147483648LL, 2147483647) ||
        !integer(source.value("number"), 0, 99999) ||
        v.value("sourceAvailable").metaType().id() != QMetaType::Bool ||
        !integer(v.value("refreshedUtc"), 0, 253402214400LL))
        return reject(error, "Invalid Kodi PVR channel identity or capabilities.");
    if (error)
        error->clear();
    return true;
}

bool GuideRules::validateLocalChannel(const QVariantMap& v, QString* error)
{
    if (!validateLocalChannelCore(v, error))
        return false;
    return validateLocalChannelOptions(v, error) && validateLocalChannelMediaKinds(v, error);
}

bool
validateLocalChannelCore(const QVariantMap& v, QString* error)
{
    if ((v.contains("horizonDays") && !integer(v.value("horizonDays"), 1, 31)) ||
        (v.contains("retentionDays") && !integer(v.value("retentionDays"), 0, 7)))
        return reject(error, "Choose a 1–31 day schedule horizon and 0–7 days of retained history.");
    if (v.contains("clockOffsetSeconds") &&
        (!integer(v.value("clockOffsetSeconds"), -31 * 86400, 31 * 86400) ||
         (v.value("clock") != "real-time" && v.value("clockOffsetSeconds").toLongLong() != 0)))
        return reject(error, "Only real-time local channels support a broadcast offset, bounded to 31 days.");
    return true;
}

bool
validateLocalChannelOptions(const QVariantMap& v, QString* error)
{
    if (!keys(v,
              {"schemaVersion",
               "id",
               "name",
               "number",
               "description",
               "groups",
               "logo",
               "presentation",
               "clock",
               "sequence",
               "seed",
               "timezone",
               "rule",
               "mediaKinds",
               "horizonDays",
               "retentionDays",
               "clockOffsetSeconds",
               "schedule"}) ||
        !integer(v.value("schemaVersion"), 1, 1) || !text(v.value("id"), 160) || !ComponentSchema::safeId(v.value("id").toString()) ||
        !text(v.value("name"), 160) || !integer(v.value("number"), 1, 99999) ||
        !QStringList{"real-time", "pause-when-off"}.contains(v.value("clock").toString()) ||
        !QStringList{"episode-order", "seeded-shuffle", "rotation", "next-unwatched"}.contains(
            v.value("sequence").toString()) ||
        !integer(v.value("seed"), 0, 2147483647) || !text(v.value("timezone"), 128) ||
        !QTimeZone(v.value("timezone").toString().toUtf8()).isValid() ||
        v.value("rule").metaType().id() != QMetaType::QVariantMap || ComponentSchema::guideRule(v.value("rule").toMap()).isEmpty())
        return reject(error,
                      "Invalid local channel definition. Check its version, name, number, clock, sequencing, timezone "
                      "and rules.");
    return true;
}

bool
GuideRules::validateLocalChannelMediaKinds(const QVariantMap& v, QString* error)
{
    if (!v.contains("mediaKinds"))
        return true;
    const auto kinds = v.value("mediaKinds").toList();
    if (v.value("mediaKinds").metaType().id() != QMetaType::QVariantList || kinds.isEmpty() || kinds.size() > 4)
        return reject(error, "Choose one to four local media types.");
    QSet<QString> seen;
    for (const auto& kind : kinds)
    {
        if (kind.metaType().id() != QMetaType::QString ||
            !QStringList{"movie", "episode", "musicvideo", "song"}.contains(kind.toString()) ||
            seen.contains(kind.toString()))
            return reject(error, "Invalid or duplicate local media type.");
        seen.insert(kind.toString());
    }
    return true;
}


bool
GuideRules::validateChannelBasics(const QVariantMap& v, QString* error)
{
    if (v.contains("logo") &&
        (v.value("logo").metaType().id() != QMetaType::QString ||
         !QRegularExpression("^artwork/logo-[0-9a-f]{64}\\.(png|jpg)$").match(v.value("logo").toString()).hasMatch()))
        return reject(error, "Choose managed content-addressed station artwork.");
    if (v.contains("presentation") && (v.value("presentation").metaType().id() != QMetaType::QVariantMap ||
                                       !ComponentSchema::validPresentation(v.value("presentation").toMap())))
        return reject(error, "Invalid shared station presentation.");
    if (v.contains("sourceEnabled") && v.value("sourceEnabled").metaType().id() != QMetaType::Bool)
        return reject(error, "Source enablement must be an explicit boolean.");
    if (v.contains("groups") && !validateChannelGroups(v, error))
        return false;
    return true;
}

bool
GuideRules::validateChannelOwner(const QVariantMap& v, QString* error)
{
    if (v.value("owner") == "guide-feed" && !validateGuideFeedOwner(v, error))
        return false;
    if (v.value("owner") == "kodi-pvr" && !validateKodiPvrOwner(v, error))
        return false;
    return true;
}

bool
GuideRules::validateChannelTiming(const QVariantMap& v, QString* error)
{
    if ((v.contains("horizonDays") && !integer(v.value("horizonDays"), 1, 31)) ||
        (v.contains("retentionDays") && !integer(v.value("retentionDays"), 0, 7)))
        return reject(error, "Choose a 1–31 day schedule horizon and 0–7 days of retained history.");
    if (v.contains("clockOffsetSeconds") &&
        (!integer(v.value("clockOffsetSeconds"), -31 * 86400, 31 * 86400) ||
         (v.value("clock") != "real-time" && v.value("clockOffsetSeconds").toLongLong() != 0)))
        return reject(error, "Only real-time local channels support a broadcast offset, bounded to 31 days.");
    return true;
}
