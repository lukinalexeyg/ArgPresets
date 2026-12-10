#pragma once

#include "targetselectorlayout.h"

#include <QObject>
#include <QPointer>

namespace ProjectExplorer {
class ArgumentsAspect;
class Project;
class Target;
}

QT_BEGIN_NAMESPACE
class QLabel;
class QListWidget;
class QToolButton;
class QWidget;
QT_END_NAMESPACE

namespace Utils { class StyledBar; }

namespace ArgPresets::Internal {

class PresetListModel;

// Injects an Argument Presets column into ProjectExplorer's MiniProjectTargetSelector
// popup (the left-sidebar Project / Kit / Build / Run selector). That widget
// lays out children by hand, so this hook parents a StyledBar + QListWidget
// into it and repositions them after each of its Resize/Show passes.
//
// Best-effort for Qt Creator 21. The selector is found by its meta-object
// class name because the lookup function is no longer exported.
// On Show/layout: place beside kit/run lists when visible; in summary-only
// (QtC hid lists with count == 1) place beside the summary content. Hide only
// when no usable layout anchor exists yet — no invented floating geometry.
//
// List: rows come from PresetListModel (Selector mode): None, then named presets
// sorted by name; or None + (custom) when there are none. The QListWidget is
// filled from the model so the injected layout code keeps working on QListWidget.
// A small Open Run Settings tool button sits at the top-right of the popup
// when the column is shown.
class TargetSelectorPresets final : public QObject
{
    Q_OBJECT

public:
    static void install(QObject *parent);

private:
    explicit TargetSelectorPresets(QObject *parent);
    ~TargetSelectorPresets() final;

    bool eventFilter(QObject *watched, QEvent *event) override;

    void attach();
    void createWidgets();
    void createOpenRunSettingsButton();
    void bindStartupProject();
    void reload();
    void rebindModel();
    void layoutColumn();
    void hideColumn();
    void layoutHeaderButton();
    void applyCurrentItem();
    void openRunSettings();
    ProjectExplorer::ArgumentsAspect *currentArguments() const;
    SelectorLayout::InjectedWidgets injectedWidgets() const;

    QPointer<QWidget> m_selector;
    QPointer<Utils::StyledBar> m_title;
    // Gear host. Not a StyledBar: the title bar's CE_ToolBar edge is the line
    // under the icon when they share a row. This host only fills toolbar color.
    QPointer<QWidget> m_openRunSettingsBar;
    QPointer<QLabel> m_titleLabel;
    QPointer<QToolButton> m_openRunSettingsButton;
    QPointer<QListWidget> m_list;
    QPointer<PresetListModel> m_model;
    QPointer<ProjectExplorer::Project> m_project;
    QPointer<ProjectExplorer::Target> m_target;
    QPointer<ProjectExplorer::ArgumentsAspect> m_args;
    bool m_updating = false;
    bool m_layouting = false;
    int m_attachRetries = 0;
};

} // namespace ArgPresets::Internal
