#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>

#include <memory>

namespace ProjectExplorer { class Project; }

namespace ArgPresets::Internal {

class ProjectPresets;
class TemplateStore;

// Plugin-level registry: one ProjectPresets per open project (created lazily),
// the global TemplateStore, and the startup project for callers that act on
// "the" project (Tools menu, locator filter, kit selector column).
class PresetStore final : public QObject
{
    Q_OBJECT

public:
    static void create(QObject *parent);
    static PresetStore *instance();

    explicit PresetStore(QObject *parent = nullptr);
    ~PresetStore() final;

    ProjectExplorer::Project *startupProject() const;

    // Null for a null project. The object lives until the project is removed.
    ProjectPresets *presetsFor(ProjectExplorer::Project *project);
    TemplateStore *templates() const { return m_templates; }

    void saveAll();

signals:
    void startupProjectChanged();

private:
    struct Entry;

    void setStartupProject(ProjectExplorer::Project *project);
    void dropProject(ProjectExplorer::Project *project);

    static PresetStore *s_instance;

    QPointer<ProjectExplorer::Project> m_startupProject;
    QHash<ProjectExplorer::Project *, std::shared_ptr<Entry>> m_entries;
    TemplateStore *m_templates = nullptr;
};

} // namespace ArgPresets::Internal
