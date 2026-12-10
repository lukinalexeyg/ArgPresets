#pragma once

#include "preset.h"

#include <QHash>
#include <QLoggingCategory>
#include <QObject>
#include <QPointer>

namespace ProjectExplorer { class Project; }

namespace ArgPresets::Internal {

Q_DECLARE_LOGGING_CATEGORY(argPresetsLog)

// Named presets are kept per project (loaded lazily from Project::namedSettings).
// The startup project is tracked only for callers that act on "the" project
// (Tools menu, locator filter, kit selector column).
class PresetStore final : public QObject
{
    Q_OBJECT

public:
    static void create(QObject *parent);
    static PresetStore *instance();

    explicit PresetStore(QObject *parent = nullptr);
    ~PresetStore() final;

    ProjectExplorer::Project *startupProject() const;

    QList<Preset> presets(ProjectExplorer::Project *project);
    // Display order only: named presets by locale-aware, case-insensitive name.
    // Does not change stored/project order.
    QList<Preset> presetsSortedByName(ProjectExplorer::Project *project);
    Preset presetById(ProjectExplorer::Project *project, const QString &id);
    int presetIndexById(ProjectExplorer::Project *project, const QString &id);

    bool isPresetNameTaken(ProjectExplorer::Project *project,
                           const QString &name,
                           const QString &exceptId = {});
    // base, or "base (2)", "base (3)", … against the project's presets.
    QString uniquePresetName(ProjectExplorer::Project *project, const QString &desiredName);
    QString addPreset(ProjectExplorer::Project *project, const QString &name, const QString &arguments);
    // Merge imported presets: always assign fresh ids (never reuse file ids),
    // uniquify names, single save + presetsChanged. Returns how many were added.
    int mergeImportedPresets(ProjectExplorer::Project *project, const QList<Preset> &incoming);
    bool updatePreset(ProjectExplorer::Project *project,
                      const QString &id,
                      const QString &name,
                      const QString &arguments);
    bool removePreset(ProjectExplorer::Project *project, const QString &id);

    QList<ArgTemplate> templates() const { return m_templates; }
    ArgTemplate templateById(const QString &id) const;
    bool isTemplateNameTaken(const QString &name, const QString &exceptId = {}) const;
    QString addTemplate(const QString &name, const QString &pattern);
    bool updateTemplate(const QString &id, const QString &name, const QString &pattern);
    bool removeTemplate(const QString &id);

    void saveAll();

signals:
    void startupProjectChanged();
    void presetsChanged(ProjectExplorer::Project *project);
    void templatesChanged();

private:
    struct ProjectState
    {
        QList<Preset> presets;
        bool saving = false;
    };

    ProjectState *state(ProjectExplorer::Project *project);
    void setStartupProject(ProjectExplorer::Project *project);
    void dropProject(ProjectExplorer::Project *project);
    void loadFromProject(ProjectExplorer::Project *project, ProjectState *state);
    void saveToProject(ProjectExplorer::Project *project, bool writeUserFile);
    void loadTemplates();
    void saveTemplates();

    static PresetStore *s_instance;

    QPointer<ProjectExplorer::Project> m_startupProject;
    QHash<ProjectExplorer::Project *, ProjectState> m_states;
    QList<ArgTemplate> m_templates;
    // Raw TemplatesJson that failed to parse; backed up before the first save.
    QString m_corruptTemplatesJson;
};

} // namespace ArgPresets::Internal
