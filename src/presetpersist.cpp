#include "presetpersist.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUuid>

namespace ArgPresets::Internal {

QString newItemId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

static QVariantMap namedSettingsToMap(const QVariant &raw)
{
    if (!raw.isValid() || raw.isNull())
        return {};

    if (raw.typeId() == QMetaType::QVariantMap)
        return raw.toMap();

    if (raw.typeId() == QMetaType::QString || raw.typeId() == QMetaType::QByteArray) {
        const QByteArray json = raw.typeId() == QMetaType::QByteArray ? raw.toByteArray()
                                                                     : raw.toString().toUtf8();
        const QJsonDocument doc = QJsonDocument::fromJson(json);
        if (doc.isObject())
            return doc.object().toVariantMap();
        if (doc.isArray()) {
            QVariantMap map;
            map.insert(QStringLiteral("presets"), doc.array().toVariantList());
            return map;
        }
    }

    return raw.toMap();
}

// Hand-edited or merged files may repeat an id; selection and delete work by id.
static QString uniqueLoadedId(const QString &id, QSet<QString> *seenIds)
{
    QString result = id;
    if (result.isEmpty() || seenIds->contains(result))
        result = newItemId();
    seenIds->insert(result);
    return result;
}

static QList<Preset> presetsFromVariant(const QVariant &value)
{
    QList<Preset> result;
    QSet<QString> seenIds;
    const QVariantList list = value.toList();
    for (const QVariant &entry : list) {
        const QVariantMap map = entry.toMap();
        Preset preset;
        preset.name = map.value(QStringLiteral("name")).toString().trimmed();
        preset.arguments = map.value(QStringLiteral("arguments")).toString();
        if (preset.name.isEmpty())
            continue;
        preset.id = uniqueLoadedId(map.value(QStringLiteral("id")).toString(), &seenIds);
        result.append(preset);
    }
    return result;
}

static QList<Preset> presetsFromJsonString(const QString &json)
{
    if (json.isEmpty())
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (doc.isArray())
        return presetsFromVariant(doc.array().toVariantList());
    if (doc.isObject())
        return presetsFromVariant(doc.object().toVariantMap().value(QStringLiteral("presets")));
    return {};
}

// Older Store/map payloads: presetsJson backup, presets list, then snippets.
static QList<Preset> presetsFromMapObject(const QVariantMap &map)
{
    const QString json = map.value(QStringLiteral("presetsJson")).toString();
    if (!json.isEmpty()) {
        const QList<Preset> fromJson = presetsFromJsonString(json);
        if (!fromJson.isEmpty() || json.trimmed() == QLatin1String("[]"))
            return fromJson;
    }
    if (map.contains(QStringLiteral("presets")))
        return presetsFromVariant(map.value(QStringLiteral("presets")));
    if (map.contains(QStringLiteral("snippets")))
        return presetsFromVariant(map.value(QStringLiteral("snippets")));
    return {};
}

QList<Preset> presetsFromNamedSettings(const QVariant &raw)
{
    if (!raw.isValid() || raw.isNull())
        return {};

    if (raw.typeId() == QMetaType::QString || raw.typeId() == QMetaType::QByteArray) {
        const QByteArray json = raw.typeId() == QMetaType::QByteArray ? raw.toByteArray()
                                                                     : raw.toString().toUtf8();
        const QJsonDocument doc = QJsonDocument::fromJson(json);
        if (doc.isArray())
            return presetsFromVariant(doc.array().toVariantList());
        if (doc.isObject())
            return presetsFromMapObject(doc.object().toVariantMap());
    }

    if (raw.typeId() == QMetaType::QVariantList)
        return presetsFromVariant(raw);

    return presetsFromMapObject(namedSettingsToMap(raw));
}

static QJsonArray presetsToJsonArray(const QList<Preset> &presets, bool includeIds)
{
    QJsonArray array;
    for (const Preset &preset : presets) {
        QJsonObject object;
        if (includeIds)
            object.insert(QStringLiteral("id"), preset.id);
        object.insert(QStringLiteral("name"), preset.name);
        object.insert(QStringLiteral("arguments"), preset.arguments);
        array.append(object);
    }
    return array;
}

QString presetsToJsonString(const QList<Preset> &presets, bool pretty, bool includeIds)
{
    const QJsonDocument::JsonFormat format = pretty ? QJsonDocument::Indented
                                                    : QJsonDocument::Compact;
    return QString::fromUtf8(
        QJsonDocument(presetsToJsonArray(presets, includeIds)).toJson(format));
}

QList<ArgTemplate> templatesFromVariant(const QVariant &value)
{
    QList<ArgTemplate> result;
    QSet<QString> seenIds;
    const QVariantList list = value.toList();
    for (const QVariant &entry : list) {
        const QVariantMap map = entry.toMap();
        ArgTemplate templ;
        templ.name = map.value(QStringLiteral("name")).toString().trimmed();
        templ.pattern = map.value(QStringLiteral("pattern")).toString();
        if (templ.name.isEmpty() || templ.pattern.isEmpty())
            continue;
        templ.id = uniqueLoadedId(map.value(QStringLiteral("id")).toString(), &seenIds);
        result.append(templ);
    }
    return result;
}

QList<ArgTemplate> templatesFromJsonString(const QString &json)
{
    if (json.isEmpty())
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (doc.isArray())
        return templatesFromVariant(doc.array().toVariantList());
    return {};
}

QString templatesToJsonString(const QList<ArgTemplate> &templates)
{
    QJsonArray array;
    for (const ArgTemplate &templ : templates) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), templ.id);
        object.insert(QStringLiteral("name"), templ.name);
        object.insert(QStringLiteral("pattern"), templ.pattern);
        array.append(object);
    }
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

QList<Preset> presetsPreparedForImport(const QList<Preset> &existing, const QList<Preset> &incoming)
{
    QList<Preset> seen = existing;
    QList<Preset> added;
    for (const Preset &incomingPreset : incoming) {
        const QString name = uniqueItemName(incomingPreset.name, seen);
        if (name.isEmpty() || isNameTaken(name, {}, seen))
            continue;
        Preset preset;
        preset.id = newItemId();
        preset.name = name;
        preset.arguments = incomingPreset.arguments;
        seen.append(preset);
        added.append(preset);
    }
    return added;
}

} // namespace ArgPresets::Internal
