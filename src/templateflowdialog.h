#pragma once

#include "preset.h"
#include "templateengine.h"

#include <QDialog>
#include <QMap>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
QT_END_NAMESPACE

namespace ArgPresets::Internal {

class ProjectPresets;
class TemplateStore;

class TemplateFlowDialog final : public QDialog
{
    Q_OBJECT

public:
    // presets may be null (no project): "save as preset" name checks are then skipped.
    // quoting follows the OS that will split the resulting Arguments line.
    TemplateFlowDialog(TemplateStore *templates,
                       ProjectPresets *presets,
                       TemplateEngine::Quoting quoting,
                       QWidget *parent = nullptr);

    // Empty store → Edit → Fill (skip Browse). Otherwise starts on Browse.
    bool run();

    QString resultArguments() const;
    bool saveAsPresetRequested() const;
    QString presetName() const;

protected:
    void reject() override;

private:
    enum class Page { Browse, Edit, Fill };

    void showPage(Page page);
    void reloadBrowse();
    void updateBrowseButtons();
    void startNewTemplate(bool firstTimeEmpty);
    void startEditSelected();
    void duplicateSelected();
    void deleteSelected();
    void useSelected();
    void saveEdit();
    void cancelOrBackFromEdit();
    void backFromFill();
    void acceptFill();
    void updateEditValidation();
    void rebuildFill(const ArgTemplate &templ);
    void updateFillOkState();
    void clearFillForm();
    ArgTemplate selectedTemplate() const;
    QString selectedId() const;

    QPointer<TemplateStore> m_templates;
    QPointer<ProjectPresets> m_presets;
    TemplateEngine::Quoting m_quoting = TemplateEngine::Quoting::None;
    QStackedWidget *m_stack = nullptr;

    // Browse
    QWidget *m_browsePage = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_browsePreview = nullptr;
    QPushButton *m_duplicateButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_useButton = nullptr;

    // Edit
    QWidget *m_editPage = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QPlainTextEdit *m_patternEdit = nullptr;
    QLabel *m_editError = nullptr;
    QPushButton *m_editSaveButton = nullptr;
    QPushButton *m_editBackButton = nullptr;
    QString m_editExceptId;
    bool m_firstTimeCreate = false;

    // Fill
    QWidget *m_fillPage = nullptr;
    QVBoxLayout *m_fillLayout = nullptr;
    QLabel *m_fillPreview = nullptr;
    QFormLayout *m_fillForm = nullptr;
    QCheckBox *m_saveAsPreset = nullptr;
    QLineEdit *m_presetName = nullptr;
    QLabel *m_fillError = nullptr;
    QPushButton *m_fillOkButton = nullptr;
    QString m_fillPattern;
    QMap<QString, QLineEdit *> m_edits;
    QMap<QString, QCheckBox *> m_flags;
};

} // namespace ArgPresets::Internal
