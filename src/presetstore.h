#pragma once

#include "preset.h"

#include <QObject>
#include <QPointer>

namespace ProjectExplorer { class Project; }

namespace ArgPresets::Internal {

class PresetStore final : public QObject
{
    Q_OBJECT

public:
    static void create(QObject *parent);
    static PresetStore *instance();

    explicit PresetStore(QObject *parent = nullptr);
    ~PresetStore() final;

    ProjectExplorer::Project *project() const;

    QList<Preset> presets() const { return m_presets; }
    // Display order only: named presets by locale-aware, case-insensitive name.
    // Does not change stored/project order.
    QList<Preset> presetsSortedByName() const;
    Preset presetById(const QString &id) const;
    int presetIndexById(const QString &id) const;
    Preset presetMatchingArguments(const QString &arguments) const;

    bool isPresetNameTaken(const QString &name, const QString &exceptId = {}) const;
    // base, or "base (2)", "base (3)", … against current project presets.
    QString uniquePresetName(const QString &desiredName) const;
    QString addPreset(const QString &name, const QString &arguments);
    // Merge imported presets: always assign fresh ids (never reuse file ids),
    // uniquify names, single save + presetsChanged. Returns how many were added.
    int mergeImportedPresets(const QList<Preset> &incoming);
    bool updatePreset(const QString &id, const QString &name, const QString &arguments);
    bool removePreset(const QString &id);

    QList<ArgTemplate> templates() const { return m_templates; }
    ArgTemplate templateById(const QString &id) const;
    bool isTemplateNameTaken(const QString &name, const QString &exceptId = {}) const;
    QString addTemplate(const QString &name, const QString &pattern);
    bool updateTemplate(const QString &id, const QString &name, const QString &pattern);
    bool removeTemplate(const QString &id);

    void saveAll();

signals:
    void projectChanged();
    void presetsChanged();
    void templatesChanged();

private:
    void setProject(ProjectExplorer::Project *project);
    void bindProject(ProjectExplorer::Project *project);
    void unbindProject();
    void loadFromProject();
    void saveToProject(bool writeUserFile);
    void loadTemplates();
    void saveTemplates();

    static PresetStore *s_instance;

    QPointer<ProjectExplorer::Project> m_project;
    QList<Preset> m_presets;
    QList<ArgTemplate> m_templates;
    bool m_savingProject = false;
};

} // namespace ArgPresets::Internal
