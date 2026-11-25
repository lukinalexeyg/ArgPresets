#include "presetstore.h"

#include "argpresetsconstants.h"
#include "presetpersist.h"

#include <coreplugin/icore.h>

#include <projectexplorer/project.h>
#include <projectexplorer/projectmanager.h>

#include <utils/qtcsettings.h>
#include <utils/store.h>

#include <QCollator>
#include <QVariant>

#include <algorithm>

using namespace Core;
using namespace ProjectExplorer;
using namespace Utils;

namespace ArgPresets::Internal {

PresetStore *PresetStore::s_instance = nullptr;

// Flatten Qt Creator Store values so JSON persist helpers can read older .user files.
static QVariant storeAwarePayload(const QVariant &raw)
{
    if (!raw.isValid() || raw.isNull())
        return {};
    if (raw.typeId() == qMetaTypeId<Store>())
        return mapFromStore(raw.value<Store>());
    if (isStore(raw))
        return mapFromStore(storeFromVariant(raw));
    if (raw.typeId() == QMetaType::QVariantMap)
        return mapFromStore(storeFromMap(raw.toMap()));
    if (raw.typeId() == QMetaType::QVariantList) {
        QVariantList out;
        for (const QVariant &entry : raw.toList())
            out.append(storeAwarePayload(entry));
        return out;
    }
    return raw;
}

void PresetStore::create(QObject *parent)
{
    Q_ASSERT(!s_instance);
    s_instance = new PresetStore(parent);
}

PresetStore *PresetStore::instance()
{
    return s_instance;
}

PresetStore::PresetStore(QObject *parent)
    : QObject(parent)
{
    loadTemplates();

    connect(ProjectManager::instance(), &ProjectManager::startupProjectChanged,
            this, [this](Project *project) { setProject(project); });
    connect(ProjectManager::instance(), &ProjectManager::aboutToRemoveProject,
            this, [this](Project *project) {
                if (project == m_project)
                    setProject(nullptr);
            });

    setProject(ProjectManager::startupProject());
}

PresetStore::~PresetStore()
{
    if (s_instance == this)
        s_instance = nullptr;
}

Project *PresetStore::project() const
{
    return m_project;
}

QList<Preset> PresetStore::presetsSortedByName() const
{
    QList<Preset> result = m_presets;
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(result.begin(), result.end(), [&collator](const Preset &a, const Preset &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return result;
}

Preset PresetStore::presetById(const QString &id) const
{
    const int index = presetIndexById(id);
    return index >= 0 ? m_presets.at(index) : Preset{};
}

int PresetStore::presetIndexById(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    for (int i = 0; i < m_presets.size(); ++i) {
        if (m_presets.at(i).id == id)
            return i;
    }
    return -1;
}

Preset PresetStore::presetMatchingArguments(const QString &arguments) const
{
    for (const Preset &preset : m_presets) {
        if (preset.arguments == arguments)
            return preset;
    }
    return {};
}

bool PresetStore::isPresetNameTaken(const QString &name, const QString &exceptId) const
{
    return isNameTaken(name, exceptId, m_presets);
}

QString PresetStore::uniquePresetName(const QString &desiredName) const
{
    return uniqueItemName(desiredName, m_presets);
}

QString PresetStore::addPreset(const QString &name, const QString &arguments)
{
    if (!m_project || name.trimmed().isEmpty() || isPresetNameTaken(name))
        return {};

    Preset preset;
    preset.id = newItemId();
    preset.name = name.trimmed();
    preset.arguments = arguments;
    m_presets.append(preset);
    saveToProject(true);
    emit presetsChanged();
    return preset.id;
}

int PresetStore::mergeImportedPresets(const QList<Preset> &incoming)
{
    if (!m_project || incoming.isEmpty())
        return 0;

    const QList<Preset> added = presetsPreparedForImport(m_presets, incoming);
    if (added.isEmpty())
        return 0;

    m_presets += added;
    saveToProject(true);
    emit presetsChanged();
    return added.size();
}

bool PresetStore::updatePreset(const QString &id, const QString &name, const QString &arguments)
{
    const int index = presetIndexById(id);
    if (index < 0 || name.trimmed().isEmpty() || isPresetNameTaken(name, id))
        return false;
    m_presets[index].name = name.trimmed();
    m_presets[index].arguments = arguments;
    saveToProject(true);
    emit presetsChanged();
    return true;
}

bool PresetStore::removePreset(const QString &id)
{
    const int index = presetIndexById(id);
    if (index < 0)
        return false;
    m_presets.removeAt(index);
    saveToProject(true);
    emit presetsChanged();
    return true;
}

ArgTemplate PresetStore::templateById(const QString &id) const
{
    for (const ArgTemplate &templ : m_templates) {
        if (templ.id == id)
            return templ;
    }
    return {};
}

bool PresetStore::isTemplateNameTaken(const QString &name, const QString &exceptId) const
{
    return isNameTaken(name, exceptId, m_templates);
}

QString PresetStore::addTemplate(const QString &name, const QString &pattern)
{
    if (name.trimmed().isEmpty() || pattern.trimmed().isEmpty() || isTemplateNameTaken(name))
        return {};
    ArgTemplate templ;
    templ.id = newItemId();
    templ.name = name.trimmed();
    templ.pattern = pattern;
    m_templates.append(templ);
    saveTemplates();
    emit templatesChanged();
    return templ.id;
}

bool PresetStore::updateTemplate(const QString &id, const QString &name, const QString &pattern)
{
    if (name.trimmed().isEmpty() || pattern.trimmed().isEmpty() || isTemplateNameTaken(name, id))
        return false;
    for (ArgTemplate &templ : m_templates) {
        if (templ.id == id) {
            templ.name = name.trimmed();
            templ.pattern = pattern;
            saveTemplates();
            emit templatesChanged();
            return true;
        }
    }
    return false;
}

bool PresetStore::removeTemplate(const QString &id)
{
    for (int i = 0; i < m_templates.size(); ++i) {
        if (m_templates.at(i).id == id) {
            m_templates.removeAt(i);
            saveTemplates();
            emit templatesChanged();
            return true;
        }
    }
    return false;
}

void PresetStore::saveAll()
{
    saveToProject(true);
    saveTemplates();
}

void PresetStore::setProject(Project *project)
{
    if (m_project == project)
        return;
    if (m_project) {
        saveToProject(true);
        unbindProject();
    }
    m_project = project;
    bindProject(m_project);
    loadFromProject();
    emit projectChanged();
    emit presetsChanged();
}

void PresetStore::bindProject(Project *project)
{
    if (!project)
        return;
    connect(project, &Project::aboutToSaveSettings, this, [this] { saveToProject(false); });
    connect(project, &Project::settingsLoaded, this, [this] {
        if (m_savingProject)
            return;
        loadFromProject();
        emit presetsChanged();
    });
}

void PresetStore::unbindProject()
{
    if (!m_project)
        return;
    disconnect(m_project, nullptr, this, nullptr);
}

void PresetStore::loadFromProject()
{
    m_presets.clear();
    if (!m_project)
        return;
    m_presets = presetsFromNamedSettings(
        storeAwarePayload(m_project->namedSettings(Constants::PROJECT_SETTINGS_KEY)));
}

void PresetStore::saveToProject(bool writeUserFile)
{
    if (!m_project || m_savingProject)
        return;

    m_project->setNamedSettings(Constants::PROJECT_SETTINGS_KEY, presetsToJsonString(m_presets));

    if (!writeUserFile)
        return;

    m_savingProject = true;
    m_project->saveSettings();
    m_savingProject = false;
}

void PresetStore::loadTemplates()
{
    m_templates.clear();
    QtcSettings *settings = ICore::settings();
    if (!settings)
        return;

    settings->withGroup(Constants::SETTINGS_GROUP, [this](QtcSettings *s) {
        const QString json = s->value(Constants::SETTINGS_TEMPLATES_JSON).toString();
        if (!json.isEmpty()) {
            m_templates = templatesFromJsonString(json);
            if (!m_templates.isEmpty() || json.trimmed() == QLatin1String("[]"))
                return;
        }

        if (m_templates.isEmpty()) {
            const int n = s->beginReadArray(QLatin1String(Constants::SETTINGS_TEMPLATES));
            for (int i = 0; i < n; ++i) {
                s->setArrayIndex(i);
                ArgTemplate templ;
                templ.id = s->value("id").toString();
                templ.name = s->value("name").toString();
                templ.pattern = s->value("pattern").toString();
                if (templ.id.isEmpty())
                    templ.id = newItemId();
                if (templ.name.isEmpty() || templ.pattern.isEmpty())
                    continue;
                m_templates.append(templ);
            }
            s->endArray();
        }

        if (m_templates.isEmpty())
            m_templates = templatesFromVariant(storeAwarePayload(s->value(Constants::SETTINGS_TEMPLATES)));
    });
}

void PresetStore::saveTemplates()
{
    QtcSettings *settings = ICore::settings();
    if (!settings)
        return;

    settings->withGroup(Constants::SETTINGS_GROUP, [this](QtcSettings *s) {
        s->remove(Constants::SETTINGS_TEMPLATES);
        s->setValue(Constants::SETTINGS_TEMPLATES_JSON, templatesToJsonString(m_templates));
    });
    settings->sync();
}

} // namespace ArgPresets::Internal
