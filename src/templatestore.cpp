#include "templatestore.h"

#include "argpresetsconstants.h"
#include "argpresetslog.h"
#include "presetpersist.h"
#include "presetsbackend.h"

#include <QJsonDocument>
#include <QJsonParseError>

namespace ArgPresets::Internal {

TemplateStore::TemplateStore(TemplateSettings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
{
    load();
}

ArgTemplate TemplateStore::templateById(const QString &id) const
{
    for (const ArgTemplate &templ : m_templates) {
        if (templ.id == id)
            return templ;
    }
    return {};
}

bool TemplateStore::isNameTaken(const QString &name, const QString &exceptId) const
{
    return ArgPresets::Internal::isNameTaken(name, exceptId, m_templates);
}

QString TemplateStore::add(const QString &name, const QString &pattern)
{
    if (name.trimmed().isEmpty() || pattern.trimmed().isEmpty() || isNameTaken(name))
        return {};
    ArgTemplate templ;
    templ.id = newItemId();
    templ.name = name.trimmed();
    templ.pattern = pattern;
    m_templates.append(templ);
    save();
    emit changed();
    return templ.id;
}

bool TemplateStore::update(const QString &id, const QString &name, const QString &pattern)
{
    if (name.trimmed().isEmpty() || pattern.trimmed().isEmpty() || isNameTaken(name, id))
        return false;
    for (ArgTemplate &templ : m_templates) {
        if (templ.id == id) {
            templ.name = name.trimmed();
            templ.pattern = pattern;
            save();
            emit changed();
            return true;
        }
    }
    return false;
}

bool TemplateStore::remove(const QString &id)
{
    for (int i = 0; i < m_templates.size(); ++i) {
        if (m_templates.at(i).id == id) {
            m_templates.removeAt(i);
            save();
            emit changed();
            return true;
        }
    }
    return false;
}

void TemplateStore::load()
{
    m_templates.clear();
    m_corruptJson.clear();
    if (!m_settings)
        return;

    const QString json = m_settings->value(QLatin1String(Constants::SETTINGS_TEMPLATES_JSON)).toString();
    if (!json.isEmpty()) {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
            // Keep the raw value; save() backs it up before overwriting.
            m_corruptJson = json;
            qCWarning(argPresetsLog)
                << "Templates JSON could not be parsed and will be backed up on the next save:"
                << parseError.errorString();
        } else {
            m_templates = templatesFromJsonString(json);
            if (!m_templates.isEmpty() || json.trimmed() == QLatin1String("[]"))
                return;
        }
    }

    const QString legacyKey = QLatin1String(Constants::SETTINGS_TEMPLATES);
    m_templates = templatesFromVariant(m_settings->readArray(legacyKey));
    if (m_templates.isEmpty())
        m_templates = templatesFromVariant(m_settings->value(legacyKey));
}

void TemplateStore::save()
{
    if (!m_settings)
        return;

    if (!m_corruptJson.isEmpty()) {
        const QString backupKey = QLatin1String(Constants::SETTINGS_TEMPLATES_JSON_CORRUPT);
        if (!m_settings->contains(backupKey))
            m_settings->setValue(backupKey, m_corruptJson);
        m_corruptJson.clear();
    }
    m_settings->remove(QLatin1String(Constants::SETTINGS_TEMPLATES));
    m_settings->setValue(QLatin1String(Constants::SETTINGS_TEMPLATES_JSON),
                         templatesToJsonString(m_templates));
    m_settings->sync();
}

} // namespace ArgPresets::Internal
