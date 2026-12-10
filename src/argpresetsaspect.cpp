#include "argpresetsaspect.h"

#include "argpresetsactions.h"
#include "argpresetsconstants.h"
#include "argpresetsdialogs.h"
#include "presetcontroller.h"
#include "presetlistmodel.h"
#include "presetstore.h"
#include "projectpresets.h"
#include "templatestore.h"

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/project.h>
#include <projectexplorer/projectmanager.h>
#include <projectexplorer/runconfiguration.h>
#include <projectexplorer/runconfigurationaspects.h>
#include <projectexplorer/target.h>

#include <utils/fancylineedit.h>
#include <utils/layoutbuilder.h>
#include <utils/utilsicons.h>

#include <QBoxLayout>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLayoutItem>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSizePolicy>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

using namespace ProjectExplorer;
using namespace Utils;

namespace ArgPresets::Internal {

static bool isTaggedForAspect(QWidget *widget, const BaseAspect *aspect)
{
    return widget && aspect && BaseAspect::aspectForWidget(widget).data() == aspect;
}

// ArgumentsAspect registers the label and the HBox host (not FancyLineEdit).
static bool isArgumentsFieldHost(QWidget *widget, const BaseAspect *aspect)
{
    return isTaggedForAspect(widget, aspect) && !qobject_cast<QLabel *>(widget);
}

static QWidget *findArgumentsFieldHostInLayout(QLayout *layout, const BaseAspect *aspect)
{
    if (!layout || !aspect)
        return nullptr;
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        if (!item)
            continue;
        if (QWidget *w = item->widget()) {
            if (isArgumentsFieldHost(w, aspect))
                return w;
            if (QWidget *found = findArgumentsFieldHostInLayout(w->layout(), aspect))
                return found;
        }
        if (QWidget *found = findArgumentsFieldHostInLayout(item->layout(), aspect))
            return found;
    }
    return nullptr;
}

static QWidget *findArgumentsFieldHostInTree(QWidget *root, const BaseAspect *aspect)
{
    if (!root || !aspect)
        return nullptr;
    if (isArgumentsFieldHost(root, aspect))
        return root;
    const QList<QWidget *> widgets = root->findChildren<QWidget *>();
    for (QWidget *w : widgets) {
        if (isArgumentsFieldHost(w, aspect))
            return w;
    }
    return nullptr;
}

static QWidget *argumentsFieldHost(QLayout *layout, const BaseAspect *aspect)
{
    if (QWidget *found = findArgumentsFieldHostInLayout(layout, aspect))
        return found;
    return findArgumentsFieldHostInTree(layout ? layout->parentWidget() : nullptr, aspect);
}

static int argumentsFormRow(QFormLayout *form, const BaseAspect *aspect)
{
    if (!form || !aspect)
        return -1;
    for (int row = 0; row < form->rowCount(); ++row) {
        QLayoutItem *field = form->itemAt(row, QFormLayout::FieldRole);
        if (field && isArgumentsFieldHost(field->widget(), aspect))
            return row;
        if (field && findArgumentsFieldHostInLayout(field->layout(), aspect))
            return row;
        if (QLayoutItem *labelItem = form->itemAt(row, QFormLayout::LabelRole);
            labelItem && isTaggedForAspect(labelItem->widget(), aspect)) {
            return row;
        }
    }
    return -1;
}

static void addWidgetAlignTop(QLayout *layout, QWidget *widget)
{
    if (auto *box = qobject_cast<QBoxLayout *>(layout))
        box->addWidget(widget, 0, Qt::AlignTop);
    else
        layout->addWidget(widget);
    layout->setAlignment(widget, Qt::AlignTop);
}

static bool addToRightOf(QWidget *field, QWidget *controls)
{
    if (!field || !controls)
        return false;
    if (QLayout *inner = field->layout()) {
        addWidgetAlignTop(inner, controls);
        return true;
    }
    if (auto *parentLayout = qobject_cast<QBoxLayout *>(
            field->parentWidget() ? field->parentWidget()->layout() : nullptr)) {
        const int index = parentLayout->indexOf(field);
        if (index >= 0) {
            parentLayout->insertWidget(index + 1, controls, 0, Qt::AlignTop);
            return true;
        }
    }
    return false;
}

static QWidget *argumentsEditorWidget(QWidget *root)
{
    if (!root)
        return nullptr;
    if (qobject_cast<FancyLineEdit *>(root) || qobject_cast<QPlainTextEdit *>(root))
        return root;
    if (QLayout *layout = root->layout()) {
        for (int i = 0; i < layout->count(); ++i) {
            QLayoutItem *item = layout->itemAt(i);
            if (!item)
                continue;
            QWidget *w = item->widget();
            if (qobject_cast<FancyLineEdit *>(w) || qobject_cast<QPlainTextEdit *>(w))
                return w;
        }
    }
    if (auto *edit = root->findChild<FancyLineEdit *>())
        return edit;
    if (auto *plain = root->findChild<QPlainTextEdit *>())
        return plain;
    return nullptr;
}

static bool isArgumentsFieldEditor(QWidget *widget)
{
    return qobject_cast<FancyLineEdit *>(widget) || qobject_cast<QPlainTextEdit *>(widget);
}

static QToolButton *stockExpandButtonNear(QWidget *editor)
{
    QWidget *parent = editor ? editor->parentWidget() : nullptr;
    auto *layout = parent ? qobject_cast<QBoxLayout *>(parent->layout()) : nullptr;
    if (!layout)
        return nullptr;
    const int editorIndex = layout->indexOf(editor);
    if (editorIndex < 0)
        return nullptr;
    for (int i = editorIndex + 1; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        QWidget *sibling = item ? item->widget() : nullptr;
        if (isArgumentsFieldEditor(sibling))
            continue;
        auto *tool = qobject_cast<QToolButton *>(sibling);
        if (!tool)
            break;
        if (tool->objectName() == QLatin1String("ArgPresets.ClearArguments"))
            continue;
        return tool;
    }
    return nullptr;
}

static void matchStockExpandChrome(QToolButton *button, QWidget *editor)
{
    if (!button)
        return;
    QToolButton *expand = stockExpandButtonNear(editor);
    if (!expand)
        return;
    button->setAutoRaise(expand->autoRaise());
    button->setToolButtonStyle(expand->toolButtonStyle());
    button->setIconSize(expand->iconSize());
    button->setSizePolicy(expand->sizePolicy());
    button->setFocusPolicy(expand->focusPolicy());
}

static bool insertImmediatelyAfterArgumentsField(QWidget *editor, QWidget *widget)
{
    if (!editor || !widget)
        return false;
    QWidget *parent = editor->parentWidget();
    auto *layout = parent ? qobject_cast<QBoxLayout *>(parent->layout()) : nullptr;
    if (!layout)
        return false;
    const int editorIndex = layout->indexOf(editor);
    if (editorIndex < 0)
        return false;
    // Skip the collapsed line edit and the expanded plain-text editor so Clear
    // sits immediately after the field, then stock Expand / Reset, then Presets.
    // VariableChooser's "Insert Variable" overlay stays parented into the line edit.
    int lastField = editorIndex;
    for (int i = editorIndex + 1; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        QWidget *sibling = item ? item->widget() : nullptr;
        if (!isArgumentsFieldEditor(sibling))
            break;
        lastField = i;
    }
    layout->insertWidget(lastField + 1, widget, 0, Qt::AlignTop);
    layout->setAlignment(widget, Qt::AlignTop);
    return true;
}

ArgPresetsAspect::ArgPresetsAspect(BuildConfiguration *bc)
    : BaseAspect(nullptr)
    , m_project(bc ? bc->project() : nullptr)
{
    setId(Constants::ASPECT_ID);
    setDisplayName(QStringLiteral("Argument Presets"));
    setLabelText(QStringLiteral("Argument Presets:"));
}

void ArgPresetsAspect::fromMap(const Store &)
{
    // Presets live in Project::namedSettings, not in the run configuration map.
}

void ArgPresetsAspect::toMap(Store &) const
{
    // Do not write (or clear) project preset data from this aspect.
}

Project *ArgPresetsAspect::project() const
{
    if (m_project)
        return m_project;
    auto *rc = qobject_cast<RunConfiguration *>(container());
    return rc ? rc->project() : nullptr;
}

ArgumentsAspect *ArgPresetsAspect::argumentsAspect() const
{
    return container() ? container()->aspect<ArgumentsAspect>() : nullptr;
}

ProjectPresets *ArgPresetsAspect::presets() const
{
    auto *store = PresetStore::instance();
    return store ? store->presetsFor(project()) : nullptr;
}

void ArgPresetsAspect::registerOnRunConfigurations()
{
    RunConfiguration::registerAspect<ArgPresetsAspect>();
}

void ArgPresetsAspect::attachToExistingRunConfigurations()
{
    for (Project *project : ProjectManager::projects()) {
        for (Target *target : project->targets()) {
            for (BuildConfiguration *bc : target->buildConfigurations()) {
                for (RunConfiguration *rc : bc->runConfigurations()) {
                    if (rc->aspect<ArgPresetsAspect>())
                        continue;
                    if (!rc->aspect<ArgumentsAspect>())
                        continue;
                    rc->registerAspect(new ArgPresetsAspect(bc), true);
                }
            }
        }
    }
}

QWidget *ArgPresetsAspect::createControls()
{
    auto *row = createSubWidget<QWidget>();
    row->setObjectName(QStringLiteral("ArgPresets.RunSettingsRow"));
    row->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->setAlignment(Qt::AlignTop);

    auto *label = createSubWidget<QLabel>();
    label->setText(QStringLiteral("Presets:"));
    label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    layout->addWidget(label, 0, Qt::AlignVCenter);

    m_combo = createSubWidget<QComboBox>();
    m_model = new PresetListModel(PresetListModel::Mode::Combo, m_combo);
    m_model->setPresets(presets());
    m_combo->setModel(m_model);
    m_combo->setMinimumContentsLength(16);
    m_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_combo->setToolTip(
        QStringLiteral("Choose (custom) to keep current arguments, or a named preset to apply it."));
    layout->addWidget(m_combo, 1, Qt::AlignTop);

    m_saveButton = createSubWidget<QPushButton>();
    m_saveButton->setText(QStringLiteral("Save"));
    m_saveButton->setToolTip(
        QStringLiteral("Save the current Command line arguments as a named preset."));
    layout->addWidget(m_saveButton, 0, Qt::AlignTop);

    m_editButton = createSubWidget<QPushButton>();
    m_editButton->setText(QStringLiteral("Edit"));
    m_editButton->setToolTip(
        QStringLiteral("Edit the name and arguments of the selected preset."));
    layout->addWidget(m_editButton, 0, Qt::AlignTop);

    m_duplicateButton = createSubWidget<QPushButton>();
    m_duplicateButton->setText(QStringLiteral("Duplicate"));
    m_duplicateButton->setToolTip(
        QStringLiteral("Duplicate the selected preset with a unique name."));
    layout->addWidget(m_duplicateButton, 0, Qt::AlignTop);

    m_deleteButton = createSubWidget<QPushButton>();
    m_deleteButton->setText(QStringLiteral("Delete"));
    m_deleteButton->setToolTip(QStringLiteral("Delete the selected preset."));
    layout->addWidget(m_deleteButton, 0, Qt::AlignTop);

    m_templateButton = createSubWidget<QPushButton>();
    m_templateButton->setText(QStringLiteral("Use template"));
    m_templateButton->setToolTip(
        QStringLiteral("Create or choose a template, fill its placeholders, and write the result into Command line arguments."));
    layout->addWidget(m_templateButton, 0, Qt::AlignTop);

    m_exportButton = createSubWidget<QPushButton>();
    m_exportButton->setText(QStringLiteral("Export"));
    m_exportButton->setToolTip(
        QStringLiteral("Export this project's named argument presets to a JSON file."));
    layout->addWidget(m_exportButton, 0, Qt::AlignTop);

    m_importButton = createSubWidget<QPushButton>();
    m_importButton->setText(QStringLiteral("Import"));
    m_importButton->setToolTip(
        QStringLiteral("Import named argument presets from a JSON file into this project."));
    layout->addWidget(m_importButton, 0, Qt::AlignTop);

    m_helpButton = createSubWidget<QPushButton>();
    m_helpButton->setText(QStringLiteral("Help"));
    m_helpButton->setToolTip(QStringLiteral("Show help for Argument Presets."));
    layout->addWidget(m_helpButton, 0, Qt::AlignTop);

    connect(m_combo, &QComboBox::activated, this, &ArgPresetsAspect::applyFromCombo);
    connect(m_combo, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!m_updatingCombo)
            updatePresetButtons();
    });
    connect(m_saveButton, &QPushButton::clicked, this, &ArgPresetsAspect::saveCurrentPreset);
    connect(m_editButton, &QPushButton::clicked, this, &ArgPresetsAspect::editSelectedPreset);
    connect(m_duplicateButton, &QPushButton::clicked, this, &ArgPresetsAspect::duplicateSelectedPreset);
    connect(m_deleteButton, &QPushButton::clicked, this, &ArgPresetsAspect::deleteSelectedPreset);
    connect(m_exportButton, &QPushButton::clicked, this, &ArgPresetsAspect::exportPresets);
    connect(m_importButton, &QPushButton::clicked, this, &ArgPresetsAspect::importPresets);
    connect(m_templateButton, &QPushButton::clicked, this, &ArgPresetsAspect::useSelectedTemplate);
    connect(m_helpButton, &QPushButton::clicked, this, [] { Actions::showHelp(); });

    // Context is the combo, so these connections die with the widgets when the
    // Run Settings page is rebuilt. The model resets only on this project's changes.
    const QPointer<ArgPresetsAspect> self(this);
    connect(m_model, &QAbstractItemModel::modelAboutToBeReset, m_combo, [self] {
        if (!self || !self->m_combo)
            return;
        self->m_previousComboId = self->m_combo->currentData(PresetListModel::PresetIdRole).toString();
        self->m_updatingCombo = true;
    });
    connect(m_model, &QAbstractItemModel::modelReset, m_combo, [self] {
        if (!self)
            return;
        self->m_updatingCombo = false;
        self->syncComboSelection(self->m_previousComboId);
    });
    if (auto *args = argumentsAspect()) {
        connect(args, &BaseAspect::changed, m_combo, [self] {
            if (self && self->m_combo) {
                self->syncComboSelection(
                    self->m_combo->currentData(PresetListModel::PresetIdRole).toString());
            }
        });
    }

    syncComboSelection({});
    return row;
}

QWidget *ArgPresetsAspect::createClearArgumentsButton()
{
    // Same widget class as ArgumentsAspect's Expand (Utils::ExpandButton).
    m_clearButton = createSubWidget<ExpandButton>();
    m_clearButton->setObjectName(QStringLiteral("ArgPresets.ClearArguments"));
    m_clearButton->setToolTip(QStringLiteral("Clear"));
    m_clearButton->setAccessibleName(QStringLiteral("Clear"));
    // ExpandButton is checkable and swaps expand/collapse arrows on toggle.
    // Clear is a one-shot action; keep Expand chrome, not the toggle.
    m_clearButton->disconnect();
    m_clearButton->setCheckable(false);
    QIcon icon = Icons::EDIT_CLEAR.icon();
    if (icon.isNull())
        icon = Icons::EDIT_CLEAR_TOOLBAR.icon();
    if (icon.isNull())
        icon = m_clearButton->style()->standardIcon(QStyle::SP_LineEditClearButton);
    m_clearButton->setIcon(icon);
    connect(m_clearButton, &QToolButton::clicked, this,
            &ArgPresetsAspect::selectCustomAndClearArguments);
    return m_clearButton;
}

void ArgPresetsAspect::addToLayoutImpl(Layouting::Layout &parent)
{
    auto *args = argumentsAspect();
    if (!args)
        return;

    QWidget *controls = createControls();
    QWidget *clearButton = createClearArgumentsButton();
    QLayout *qlayout = qobject_cast<QLayout *>(parent.product());

    if (placeOnArgumentsRow(qlayout, clearButton, controls))
        return;

    // Factories are applied after the run configuration's own aspects, so Arguments
    // is usually already in the layout. If not, wait until createConfigurationWidget
    // has finished adding every aspect (widgets then have a parent for tree search).
    QTimer::singleShot(0, controls, [this, controls, clearButton, qlayout] {
        if (placeOnArgumentsRow(qlayout, clearButton, controls))
            return;
        if (!controls || controls->parentWidget())
            return;
        if (auto *form = qobject_cast<QFormLayout *>(qlayout)) {
            form->addRow(QStringLiteral("Argument Presets"), controls);
            form->setAlignment(controls, Qt::AlignTop);
        } else if (qlayout) {
            addWidgetAlignTop(qlayout, controls);
        }
    });
}

bool ArgPresetsAspect::placeOnArgumentsRow(QLayout *layout, QWidget *clearButton, QWidget *controls)
{
    auto *args = argumentsAspect();
    if (!args)
        return false;

    QWidget *host = argumentsFieldHost(layout, args);
    if (!host)
        return false;

    if (clearButton && !clearButton->parentWidget()) {
        QWidget *editor = argumentsEditorWidget(host);
        if (!editor) {
            if (auto *inner = qobject_cast<QBoxLayout *>(host->layout())) {
                if (inner->count() > 0)
                    editor = inner->itemAt(0) ? inner->itemAt(0)->widget() : nullptr;
            }
        }
        if (insertImmediatelyAfterArgumentsField(editor, clearButton))
            matchStockExpandChrome(qobject_cast<QToolButton *>(clearButton), editor);
    }

    if (controls && !controls->parentWidget()) {
        if (!addToRightOf(host, controls)) {
            if (auto *form = qobject_cast<QFormLayout *>(layout)) {
                const int row = argumentsFormRow(form, args);
                if (row >= 0) {
                    form->insertRow(row + 1, QStringLiteral("Argument Presets"), controls);
                    form->setAlignment(controls, Qt::AlignTop);
                }
            }
        }
    }

    const bool clearOk = !clearButton || clearButton->parentWidget();
    const bool controlsOk = !controls || controls->parentWidget();
    return clearOk && controlsOk;
}

void ArgPresetsAspect::syncComboSelection(const QString &previousId)
{
    if (!m_combo || !m_model)
        return;

    // The model rows are already current; only pick the selected row.
    auto *args = argumentsAspect();
    const QString current = args ? args->unexpandedArguments() : QString();
    m_updatingCombo = true;
    m_combo->setCurrentIndex(m_model->rowForSelection(previousId, current));
    m_updatingCombo = false;
    updatePresetButtons();
}

void ArgPresetsAspect::updatePresetButtons()
{
    ProjectPresets *projectPresets = presets();
    auto *args = argumentsAspect();
    const bool contextOk = projectPresets && args;
    const bool namedSelected = contextOk && m_combo
        && m_combo->currentIndex() > 0
        && !m_combo->currentData(PresetListModel::PresetIdRole).toString().isEmpty()
        && m_combo->currentData(PresetListModel::RowKindRole).toInt()
               == int(PresetListModel::RowKind::Preset);
    const bool hasArguments = contextOk && args && !args->unexpandedArguments().trimmed().isEmpty();

    if (m_combo)
        m_combo->setEnabled(contextOk);
    if (m_saveButton)
        m_saveButton->setEnabled(hasArguments);
    if (m_editButton)
        m_editButton->setEnabled(namedSelected);
    if (m_duplicateButton)
        m_duplicateButton->setEnabled(namedSelected);
    if (m_deleteButton)
        m_deleteButton->setEnabled(namedSelected);
    const bool hasPresets = contextOk && !projectPresets->presets().isEmpty();
    if (m_exportButton)
        m_exportButton->setEnabled(hasPresets);
    if (m_importButton)
        m_importButton->setEnabled(contextOk);
    if (m_templateButton)
        m_templateButton->setEnabled(contextOk);
}

void ArgPresetsAspect::selectCustom()
{
    // After applyNone / setArguments: syncComboSelection may keep a named id when
    // the line matches nothing, or pick a named preset with empty arguments.
    // Force (custom) as the kit/run selector None result.
    if (!m_combo)
        return;
    m_updatingCombo = true;
    m_combo->setCurrentIndex(0);
    m_updatingCombo = false;
    updatePresetButtons();
}

void ArgPresetsAspect::selectCustomAndClearArguments()
{
    PresetController(argumentsAspect(), presets()).applyNone();
    selectCustom();
}

void ArgPresetsAspect::selectPresetById(const QString &id)
{
    if (!m_combo || !m_model || id.isEmpty())
        return;
    const int index = m_model->rowForId(id);
    if (index < 0)
        return;
    m_updatingCombo = true;
    m_combo->setCurrentIndex(index);
    m_updatingCombo = false;
    updatePresetButtons();
}

void ArgPresetsAspect::applyFromCombo(int index)
{
    if (m_updatingCombo || !m_combo || index < 0)
        return;
    updatePresetButtons();
    if (m_combo->itemData(index, PresetListModel::RowKindRole).toInt()
        != int(PresetListModel::RowKind::Preset))
        return;
    PresetController(argumentsAspect(), presets())
        .applyPreset(m_combo->itemData(index, PresetListModel::PresetIdRole).toString());
}

void ArgPresetsAspect::saveCurrentPreset()
{
    auto *args = argumentsAspect();
    QWidget *parent = m_saveButton ? static_cast<QWidget *>(m_saveButton) : nullptr;
    ProjectPresets *projectPresets = presets();
    if (!projectPresets) {
        Dialogs::showWarning(parent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("Open a project to save argument presets."));
        return;
    }
    if (!args) {
        Dialogs::showWarning(parent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("No Command line arguments field on this run configuration."));
        return;
    }

    QString name;
    QString arguments = args->unexpandedArguments();
    if (arguments.trimmed().isEmpty())
        return;
    if (!Dialogs::promptPreset(parent,
                              projectPresets,
                              QStringLiteral("Save Current Arguments"),
                              QStringLiteral("Preset name:"),
                              {},
                              &name,
                              &arguments))
        return;
    const QString newId = projectPresets->add(name, arguments);
    if (newId.isEmpty()) {
        Dialogs::showWarning(parent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The preset \"%1\" could not be saved.").arg(name));
        return;
    }
    selectPresetById(newId);
    PresetController(args, projectPresets).applyPreset(newId);
}

void ArgPresetsAspect::editSelectedPreset()
{
    if (!m_combo)
        return;
    auto *args = argumentsAspect();
    const int index = m_combo->currentIndex();
    const QString id = m_combo->itemData(index, PresetListModel::PresetIdRole).toString();
    QWidget *parent = m_editButton ? static_cast<QWidget *>(m_editButton) : nullptr;
    ProjectPresets *projectPresets = presets();
    if (!projectPresets || index <= 0 || id.isEmpty()
        || m_combo->itemData(index, PresetListModel::RowKindRole).toInt()
               != int(PresetListModel::RowKind::Preset))
        return;

    Preset preset = projectPresets->presetById(id);
    if (preset.isNull())
        return;
    QString name = preset.name;
    QString arguments = preset.arguments;
    if (!Dialogs::promptPreset(parent,
                              projectPresets,
                              QStringLiteral("Edit Preset"),
                              QStringLiteral("Name:"),
                              id,
                              &name,
                              &arguments))
        return;
    if (!projectPresets->update(id, name, arguments)) {
        Dialogs::showWarning(parent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The preset \"%1\" could not be saved. "
                                            "It may have been deleted meanwhile.").arg(name));
        return;
    }
    PresetController(args, projectPresets).applyPreset(id);
}

void ArgPresetsAspect::duplicateSelectedPreset()
{
    if (!m_combo)
        return;
    const int index = m_combo->currentIndex();
    const QString id = m_combo->itemData(index, PresetListModel::PresetIdRole).toString();
    ProjectPresets *projectPresets = presets();
    if (!projectPresets || index <= 0 || id.isEmpty()
        || m_combo->itemData(index, PresetListModel::RowKindRole).toInt()
               != int(PresetListModel::RowKind::Preset))
        return;

    const Preset preset = projectPresets->presetById(id);
    if (preset.isNull())
        return;

    const QString newName = projectPresets->uniqueName(preset.name);
    const QString newId = projectPresets->add(newName, preset.arguments);
    if (newId.isEmpty())
        return;

    // The model already reset via changed(); keep the clone selected
    // (argument match would prefer the original).
    selectPresetById(newId);
    PresetController(argumentsAspect(), projectPresets).applyPreset(newId);
}

void ArgPresetsAspect::deleteSelectedPreset()
{
    if (!m_combo)
        return;
    // Always delete by the selected combo item's preset id, never by index.
    const int index = m_combo->currentIndex();
    const QString id = m_combo->itemData(index, PresetListModel::PresetIdRole).toString();
    QWidget *parent = m_deleteButton ? static_cast<QWidget *>(m_deleteButton) : nullptr;
    ProjectPresets *projectPresets = presets();
    if (!projectPresets || index <= 0 || id.isEmpty()
        || m_combo->itemData(index, PresetListModel::RowKindRole).toInt()
               != int(PresetListModel::RowKind::Preset))
        return;
    if (Dialogs::confirmDelete(parent, QStringLiteral("Delete this preset?")))
        projectPresets->remove(id);
}

void ArgPresetsAspect::exportPresets()
{
    QWidget *parent = m_exportButton ? static_cast<QWidget *>(m_exportButton) : nullptr;
    Actions::exportPresets(parent, project());
}

void ArgPresetsAspect::importPresets()
{
    QWidget *parent = m_importButton ? static_cast<QWidget *>(m_importButton) : nullptr;
    Actions::importPresets(parent, project());
}

void ArgPresetsAspect::useSelectedTemplate()
{
    auto *args = argumentsAspect();
    QWidget *parent = m_templateButton ? static_cast<QWidget *>(m_templateButton) : nullptr;
    if (!PresetStore::instance() || !args) {
        Dialogs::showWarning(parent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("No Command line arguments field on this run configuration."));
        return;
    }

    QString arguments;
    const auto *rc = qobject_cast<const RunConfiguration *>(container());
    if (!Actions::pickAndFillTemplate(&arguments, parent, project(), Actions::quotingFor(rc)))
        return;
    args->setArguments(arguments);
}

} // namespace ArgPresets::Internal
