#include "presetstore.h"

#include "argpresetsconstants.h"
#include "presetpersist.h"

#include <coreplugin/icore.h>

#include <projectexplorer/project.h>
#include <projectexplorer/projectmanager.h>

#include <utils/qtcsettings.h>
#include <utils/store.h>

#include <QCollator>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QVariant>

#include <algorithm>

using namespace Core;
using namespace ProjectExplorer;
using namespace Utils;

namespace ArgPresets::Internal {

Q_LOGGING_CATEGORY(argPresetsLog, "qtc.argpresets", QtWarningMsg)

PresetStore *PresetStore::s_instance = nullptr;

static const char kTemplatesJsonCorruptKey[] = "TemplatesJson.corrupt";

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
            this, [this](Project *project) { setStartupProject(project); });
    connect(ProjectManager::instance(), &ProjectManager::aboutToRemoveProject,
            this, [this](Project *project) {
                if (project == m_startupProject)
                    setStartupProject(nullptr);
                dropProject(project);
            });

    m_startupProject = ProjectManager::startupProject();
}

PresetStore::~PresetStore()
{
    if (s_instance == this)
        s_instance = nullptr;
}

Project *PresetStore::startupProject() const
{
    return m_startupProject;
}

QList<Preset> PresetStore::presets(Project *project)
{
    const ProjectState *s = state(project);
    return s ? s->presets : QList<Preset>{};
}

QList<Preset> PresetStore::presetsSortedByName(Project *project)
{
    QList<Preset> result = presets(project);
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(result.begin(), result.end(), [&collator](const Preset &a, const Preset &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return result;
}

Preset PresetStore::presetById(Project *project, const QString &id)
{
    const ProjectState *s = state(project);
    const int index = presetIndexById(project, id);
    return s && index >= 0 ? s->presets.at(index) : Preset{};
}

int PresetStore::presetIndexById(Project *project, const QString &id)
{
    const ProjectState *s = state(project);
    if (!s || id.isEmpty())
        return -1;
    for (int i = 0; i < s->presets.size(); ++i) {
        if (s->presets.at(i).id == id)
            return i;
    }
    return -1;
}

bool PresetStore::isPresetNameTaken(Project *project, const QString &name, const QString &exceptId)
{
    const ProjectState *s = state(project);
    return s && isNameTaken(name, exceptId, s->presets);
}

QString PresetStore::uniquePresetName(Project *project, const QString &desiredName)
{
    const ProjectState *s = state(project);
    return uniqueItemName(desiredName, s ? s->presets : QList<Preset>{});
}

QString PresetStore::addPreset(Project *project, const QString &name, const QString &arguments)
{
    ProjectState *s = state(project);
    if (!s || name.trimmed().isEmpty() || isNameTaken(name, {}, s->presets))
        return {};

    Preset preset;
    preset.id = newItemId();
    preset.name = name.trimmed();
    preset.arguments = arguments;
    s->presets.append(preset);
    saveToProject(project, true);
    emit presetsChanged(project);
    return preset.id;
}

int PresetStore::mergeImportedPresets(Project *project, const QList<Preset> &incoming)
{
    ProjectState *s = state(project);
    if (!s || incoming.isEmpty())
        return 0;

    const QList<Preset> added = presetsPreparedForImport(s->presets, incoming);
    if (added.isEmpty())
        return 0;

    s->presets += added;
    saveToProject(project, true);
    emit presetsChanged(project);
    return added.size();
}

bool PresetStore::updatePreset(Project *project,
                               const QString &id,
                               const QString &name,
                               const QString &arguments)
{
    ProjectState *s = state(project);
    const int index = presetIndexById(project, id);
    if (!s || index < 0 || name.trimmed().isEmpty() || isNameTaken(name, id, s->presets))
        return false;
    s->presets[index].name = name.trimmed();
    s->presets[index].arguments = arguments;
    saveToProject(project, true);
    emit presetsChanged(project);
    return true;
}

bool PresetStore::removePreset(Project *project, const QString &id)
{
    ProjectState *s = state(project);
    const int index = presetIndexById(project, id);
    if (!s || index < 0)
        return false;
    s->presets.removeAt(index);
    saveToProject(project, true);
    emit presetsChanged(project);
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
    const QList<Project *> projects = m_states.keys();
    for (Project *project : projects)
        saveToProject(project, true);
    saveTemplates();
}

PresetStore::ProjectState *PresetStore::state(Project *project)
{
    if (!project)
        return nullptr;

    auto it = m_states.find(project);
    if (it != m_states.end())
        return &it.value();

    it = m_states.insert(project, ProjectState{});
    loadFromProject(project, &it.value());

    connect(project, &Project::aboutToSaveSettings, this, [this, project] {
        saveToProject(project, false);
    });
    connect(project, &Project::settingsLoaded, this, [this, project] {
        auto found = m_states.find(project);
        if (found == m_states.end() || found->saving)
            return;
        loadFromProject(project, &found.value());
        emit presetsChanged(project);
    });
    connect(project, &QObject::destroyed, this, [this, project] { m_states.remove(project); });

    return &it.value();
}

void PresetStore::setStartupProject(Project *project)
{
    if (m_startupProject == project)
        return;
    m_startupProject = project;
    emit startupProjectChanged();
}

void PresetStore::dropProject(Project *project)
{
    if (!m_states.contains(project))
        return;
    saveToProject(project, true);
    disconnect(project, nullptr, this, nullptr);
    m_states.remove(project);
}

void PresetStore::loadFromProject(Project *project, ProjectState *state)
{
    state->presets = presetsFromNamedSettings(
        storeAwarePayload(project->namedSettings(Constants::PROJECT_SETTINGS_KEY)));
}

void PresetStore::saveToProject(Project *project, bool writeUserFile)
{
    auto it = m_states.find(project);
    if (it == m_states.end() || it->saving)
        return;

    project->setNamedSettings(Constants::PROJECT_SETTINGS_KEY, presetsToJsonString(it->presets));

    if (!writeUserFile)
        return;

    it->saving = true;
    project->saveSettings();
    it = m_states.find(project);
    if (it != m_states.end())
        it->saving = false;
}

void PresetStore::loadTemplates()
{
    m_templates.clear();
    m_corruptTemplatesJson.clear();
    QtcSettings *settings = ICore::settings();
    if (!settings)
        return;

    settings->withGroup(Constants::SETTINGS_GROUP, [this](QtcSettings *s) {
        const QString json = s->value(Constants::SETTINGS_TEMPLATES_JSON).toString();
        if (!json.isEmpty()) {
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
                // Keep the raw value; saveTemplates() backs it up before overwriting.
                m_corruptTemplatesJson = json;
                qCWarning(argPresetsLog)
                    << "Templates JSON could not be parsed and will be backed up on the next save:"
                    << parseError.errorString();
            } else {
                m_templates = templatesFromJsonString(json);
                if (!m_templates.isEmpty() || json.trimmed() == QLatin1String("[]"))
                    return;
            }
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
        if (!m_corruptTemplatesJson.isEmpty()) {
            if (!s->contains(kTemplatesJsonCorruptKey))
                s->setValue(kTemplatesJsonCorruptKey, m_corruptTemplatesJson);
            m_corruptTemplatesJson.clear();
        }
        s->remove(Constants::SETTINGS_TEMPLATES);
        s->setValue(Constants::SETTINGS_TEMPLATES_JSON, templatesToJsonString(m_templates));
    });
    settings->sync();
}

} // namespace ArgPresets::Internal
