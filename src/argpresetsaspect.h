#pragma once

#include <utils/aspects.h>
#include <utils/widgets.h>

#include <QPointer>

QT_BEGIN_NAMESPACE
class QComboBox;
class QPushButton;
QT_END_NAMESPACE

namespace ProjectExplorer {
class ArgumentsAspect;
class BuildConfiguration;
class Project;
}

namespace ArgPresets::Internal {

class PresetListModel;
class ProjectPresets;

class ArgPresetsAspect final : public Utils::BaseAspect
{
    Q_OBJECT

public:
    explicit ArgPresetsAspect(ProjectExplorer::BuildConfiguration *bc);

    void addToLayoutImpl(Layouting::Layout &parent) override;
    void fromMap(const Utils::Store &map) override;
    void toMap(Utils::Store &map) const override;

    static void registerOnRunConfigurations();
    static void attachToExistingRunConfigurations();

    // Kit/run selector "None": (custom) in the combo after arguments were cleared.
    void selectCustom();
    // Kit/run selector "None": (custom) in the combo, then empty Arguments.
    void selectCustomAndClearArguments();

private:
    ProjectExplorer::Project *project() const;
    ProjectExplorer::ArgumentsAspect *argumentsAspect() const;
    ProjectPresets *presets() const;
    QWidget *createControls();
    QWidget *createClearArgumentsButton();
    void syncComboSelection(const QString &previousId);
    void updatePresetButtons();
    void applyFromCombo(int index);
    void saveCurrentPreset();
    void editSelectedPreset();
    void duplicateSelectedPreset();
    void deleteSelectedPreset();
    void useSelectedTemplate();
    void exportPresets();
    void importPresets();
    void selectPresetById(const QString &id);
    bool placeOnArgumentsRow(QLayout *layout, QWidget *clearButton, QWidget *controls);

    QPointer<ProjectExplorer::Project> m_project;
    QPointer<PresetListModel> m_model;
    QPointer<QComboBox> m_combo;
    QPointer<Utils::ExpandButton> m_clearButton;
    QPointer<QPushButton> m_saveButton;
    QPointer<QPushButton> m_editButton;
    QPointer<QPushButton> m_duplicateButton;
    QPointer<QPushButton> m_deleteButton;
    QPointer<QPushButton> m_exportButton;
    QPointer<QPushButton> m_importButton;
    QPointer<QPushButton> m_templateButton;
    QPointer<QPushButton> m_helpButton;
    QString m_previousComboId;
    bool m_updatingCombo = false;
};

} // namespace ArgPresets::Internal
