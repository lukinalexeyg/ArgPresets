#include "presetstore.h"

#include "argpresetsconstants.h"
#include "presetsbackend.h"
#include "projectpresets.h"
#include "templatestore.h"

#include <coreplugin/icore.h>

#include <projectexplorer/project.h>
#include <projectexplorer/projectmanager.h>

#include <utils/qtcsettings.h>
#include <utils/store.h>

#include <QVariant>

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

// Presets of one project in Project::namedSettings (written to the .user file).
class ProjectPresetsBackend final : public PresetsBackend
{
public:
    explicit ProjectPresetsBackend(Project *project)
        : m_project(project)
    {}

    QVariant load() override
    {
        if (!m_project)
            return {};
        return storeAwarePayload(m_project->namedSettings(Constants::PROJECT_SETTINGS_KEY));
    }

    void save(const QString &json, bool writeUserFile) override
    {
        if (!m_project)
            return;
        m_project->setNamedSettings(Constants::PROJECT_SETTINGS_KEY, json);
        if (writeUserFile)
            m_project->saveSettings();
    }

private:
    QPointer<Project> m_project;
};

// Global templates in ICore::settings(), group ArgPresets.
class QtcTemplateSettings final : public TemplateSettings
{
public:
    QVariant value(const QString &key) const override
    {
        QVariant result;
        withGroup([&](QtcSettings *s) { result = storeAwarePayload(s->value(keyFromString(key))); });
        return result;
    }

    void setValue(const QString &key, const QVariant &value) override
    {
        withGroup([&](QtcSettings *s) { s->setValue(keyFromString(key), value); });
    }

    bool contains(const QString &key) const override
    {
        bool result = false;
        withGroup([&](QtcSettings *s) { result = s->contains(keyFromString(key)); });
        return result;
    }

    void remove(const QString &key) override
    {
        withGroup([&](QtcSettings *s) { s->remove(keyFromString(key)); });
    }

    QVariantList readArray(const QString &key) const override
    {
        QVariantList result;
        withGroup([&](QtcSettings *s) {
            const int n = s->beginReadArray(key);
            for (int i = 0; i < n; ++i) {
                s->setArrayIndex(i);
                QVariantMap map;
                map.insert(QStringLiteral("id"), s->value("id"));
                map.insert(QStringLiteral("name"), s->value("name"));
                map.insert(QStringLiteral("pattern"), s->value("pattern"));
                result.append(map);
            }
            s->endArray();
        });
        return result;
    }

    void sync() override
    {
        if (QtcSettings *settings = ICore::settings())
            settings->sync();
    }

private:
    template<typename Function>
    static void withGroup(const Function &function)
    {
        if (QtcSettings *settings = ICore::settings())
            settings->withGroup(Constants::SETTINGS_GROUP, function);
    }
};

struct PresetStore::Entry
{
    ProjectPresetsBackend backend;
    ProjectPresets *presets = nullptr;

    explicit Entry(Project *project)
        : backend(project)
    {}
    ~Entry() { delete presets; }
};

static QtcTemplateSettings *templateSettings()
{
    static QtcTemplateSettings settings;
    return &settings;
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
    , m_templates(new TemplateStore(templateSettings(), this))
{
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

ProjectPresets *PresetStore::presetsFor(Project *project)
{
    if (!project)
        return nullptr;

    const auto it = m_entries.constFind(project);
    if (it != m_entries.constEnd())
        return (*it)->presets;

    auto entry = std::make_shared<Entry>(project);
    entry->presets = new ProjectPresets(&entry->backend, this);
    ProjectPresets *presets = entry->presets;
    m_entries.insert(project, entry);

    connect(project, &Project::aboutToSaveSettings, presets, [presets] { presets->save(false); });
    connect(project, &Project::settingsLoaded, presets, [presets] { presets->reload(); });
    connect(project, &QObject::destroyed, this, [this, project] { m_entries.remove(project); });

    return presets;
}

void PresetStore::saveAll()
{
    for (const auto &entry : std::as_const(m_entries))
        entry->presets->save(true);
    m_templates->save();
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
    const auto it = m_entries.constFind(project);
    if (it == m_entries.constEnd())
        return;
    const std::shared_ptr<Entry> entry = *it;
    entry->presets->save(true);
    disconnect(project, nullptr, entry->presets, nullptr);
    disconnect(project, nullptr, this, nullptr);
    m_entries.remove(project);
}

} // namespace ArgPresets::Internal
