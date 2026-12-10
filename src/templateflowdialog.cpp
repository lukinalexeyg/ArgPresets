#include "templateflowdialog.h"

#include "argpresetsdialogs.h"
#include "presetpersist.h"
#include "projectpresets.h"
#include "templateengine.h"
#include "templatestore.h"

#include <utils/theme/theme.h>

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace ArgPresets::Internal {

namespace {

constexpr int kDialogWidth = 720;
constexpr int kDialogMinWidth = 640;
constexpr int kDialogHeight = 460;
constexpr int kDialogMinHeight = 360;
constexpr int kIdRole = Qt::UserRole;

const QString kDefaultPattern = QStringLiteral(
    "--api-host {host=localhost} --api-user {user} --api-password {password} {?--test}");

QLabel *makeErrorLabel(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setMinimumHeight(label->fontMetrics().lineSpacing());
    if (Utils::Theme *theme = Utils::creatorTheme()) {
        QPalette pal = label->palette();
        pal.setColor(QPalette::WindowText, theme->color(Utils::Theme::TextColorError));
        label->setPalette(pal);
    }
    return label;
}

QPlainTextEdit *makePatternEdit(QWidget *parent, const QString &text)
{
    auto *edit = new QPlainTextEdit(parent);
    edit->setPlainText(text);
    edit->setPlaceholderText(kDefaultPattern);
    edit->setTabChangesFocus(true);
    edit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    edit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    edit->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    const QFontMetrics fm(edit->font());
    const int h = fm.lineSpacing() * 3
                  + int(edit->document()->documentMargin()) * 2
                  + edit->frameWidth() * 2
                  + 6;
    edit->setMinimumHeight(h);
    return edit;
}

} // namespace

TemplateFlowDialog::TemplateFlowDialog(TemplateStore *templates,
                                       ProjectPresets *presets,
                                       TemplateEngine::Quoting quoting,
                                       QWidget *parent)
    : QDialog(parent)
    , m_templates(templates)
    , m_presets(presets)
    , m_quoting(quoting)
{
    setWindowTitle(QStringLiteral("Use Template"));
    setModal(true);
    // Shared initial size for Browse / Edit / Fill; user may resize freely.
    resize(kDialogWidth, kDialogHeight);
    setMinimumSize(kDialogMinWidth, kDialogMinHeight);
    setSizeGripEnabled(true);

    auto *root = new QVBoxLayout(this);
    m_stack = new QStackedWidget(this);
    root->addWidget(m_stack, 1);

    // --- Browse ---
    m_browsePage = new QWidget(m_stack);
    auto *browseLayout = new QVBoxLayout(m_browsePage);
    auto *hint = new QLabel(
        QStringLiteral("Choose a template, or create one. Use fills {placeholders} into Command line arguments."),
        m_browsePage);
    hint->setWordWrap(true);
    browseLayout->addWidget(hint);

    m_list = new QListWidget(m_browsePage);
    m_list->setAlternatingRowColors(true);
    browseLayout->addWidget(m_list, 1);

    m_browsePreview = new QLabel(m_browsePage);
    m_browsePreview->setWordWrap(true);
    m_browsePreview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_browsePreview->setObjectName(QStringLiteral("ArgPresets.TemplatePreview"));
    browseLayout->addWidget(m_browsePreview);

    Dialogs::addButtonBoxSpacing(browseLayout);
    // Footer: New | Duplicate | Edit | Delete  stretch  Use | Cancel
    auto *browseFooter = new QHBoxLayout;
    auto *addButton = new QPushButton(QStringLiteral("New"), m_browsePage);
    m_duplicateButton = new QPushButton(QStringLiteral("Duplicate"), m_browsePage);
    m_editButton = new QPushButton(QStringLiteral("Edit"), m_browsePage);
    m_deleteButton = new QPushButton(QStringLiteral("Delete"), m_browsePage);
    m_useButton = new QPushButton(QStringLiteral("Use"), m_browsePage);
    auto *browseCancel = new QPushButton(QStringLiteral("Cancel"), m_browsePage);
    m_useButton->setDefault(true);
    browseFooter->addWidget(addButton);
    browseFooter->addWidget(m_duplicateButton);
    browseFooter->addWidget(m_editButton);
    browseFooter->addWidget(m_deleteButton);
    browseFooter->addStretch(1);
    browseFooter->addWidget(m_useButton);
    browseFooter->addWidget(browseCancel);
    browseLayout->addLayout(browseFooter);

    connect(addButton, &QPushButton::clicked, this, [this] { startNewTemplate(false); });
    connect(m_duplicateButton, &QPushButton::clicked, this, &TemplateFlowDialog::duplicateSelected);
    connect(m_editButton, &QPushButton::clicked, this, &TemplateFlowDialog::startEditSelected);
    connect(m_deleteButton, &QPushButton::clicked, this, &TemplateFlowDialog::deleteSelected);
    connect(m_useButton, &QPushButton::clicked, this, &TemplateFlowDialog::useSelected);
    connect(browseCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_list, &QListWidget::itemSelectionChanged, this, &TemplateFlowDialog::updateBrowseButtons);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) { useSelected(); });

    m_stack->addWidget(m_browsePage);

    // --- Edit ---
    m_editPage = new QWidget(m_stack);
    auto *editLayout = new QVBoxLayout(m_editPage);
    editLayout->addWidget(new QLabel(QStringLiteral("Name:"), m_editPage));
    m_nameEdit = new QLineEdit(m_editPage);
    m_nameEdit->setPlaceholderText(QStringLiteral("Template name"));
    editLayout->addWidget(m_nameEdit);
    editLayout->addWidget(new QLabel(QStringLiteral("Pattern:"), m_editPage));
    m_patternEdit = makePatternEdit(m_editPage, {});
    editLayout->addWidget(m_patternEdit, 1);
    auto *editHint = new QLabel(
        QStringLiteral("{name}, {name=default}, {?--flag}. Repeated names share one field. Values with spaces or special characters are quoted for the run device's OS, unless the pattern already quotes them (\"{path}\"). Names containing password/passwd/secret/token are masked."),
        m_editPage);
    editHint->setWordWrap(true);
    editLayout->addWidget(editHint);
    m_editError = makeErrorLabel(m_editPage);
    editLayout->addWidget(m_editError);

    Dialogs::addButtonBoxSpacing(editLayout);
    // Footer: Back left; Save | Cancel on the right. Cancel ≠ Back.
    auto *editFooter = new QHBoxLayout;
    m_editBackButton = new QPushButton(QStringLiteral("Back"), m_editPage);
    m_editSaveButton = new QPushButton(QStringLiteral("Save"), m_editPage);
    auto *editCancel = new QPushButton(QStringLiteral("Cancel"), m_editPage);
    m_editSaveButton->setDefault(true);
    editFooter->addWidget(m_editBackButton);
    editFooter->addStretch(1);
    editFooter->addWidget(m_editSaveButton);
    editFooter->addWidget(editCancel);
    editLayout->addLayout(editFooter);

    connect(m_editSaveButton, &QPushButton::clicked, this, &TemplateFlowDialog::saveEdit);
    connect(m_editBackButton, &QPushButton::clicked, this, &TemplateFlowDialog::cancelOrBackFromEdit);
    connect(editCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_nameEdit, &QLineEdit::textChanged, this, &TemplateFlowDialog::updateEditValidation);
    connect(m_patternEdit, &QPlainTextEdit::textChanged, this, &TemplateFlowDialog::updateEditValidation);

    m_stack->addWidget(m_editPage);

    // --- Fill ---
    m_fillPage = new QWidget(m_stack);
    m_fillLayout = new QVBoxLayout(m_fillPage);
    m_fillPreview = new QLabel(m_fillPage);
    m_fillPreview->setWordWrap(true);
    m_fillPreview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_fillLayout->addWidget(m_fillPreview);

    m_fillForm = new QFormLayout;
    m_fillLayout->addLayout(m_fillForm);

    m_saveAsPreset = new QCheckBox(QStringLiteral("Save result as preset"), m_fillPage);
    m_presetName = new QLineEdit(m_fillPage);
    m_presetName->setPlaceholderText(QStringLiteral("Preset name"));
    m_presetName->setEnabled(false);
    connect(m_saveAsPreset, &QCheckBox::toggled, m_presetName, &QLineEdit::setEnabled);
    m_fillLayout->addWidget(m_saveAsPreset);
    m_fillLayout->addWidget(m_presetName);
    m_fillError = makeErrorLabel(m_fillPage);
    m_fillLayout->addWidget(m_fillError);
    m_fillLayout->addStretch(1);

    Dialogs::addButtonBoxSpacing(m_fillLayout);
    // Footer: Back left; OK | Cancel on the right. Cancel ≠ Back.
    auto *fillFooter = new QHBoxLayout;
    auto *fillBack = new QPushButton(QStringLiteral("Back"), m_fillPage);
    m_fillOkButton = new QPushButton(QStringLiteral("OK"), m_fillPage);
    auto *fillCancel = new QPushButton(QStringLiteral("Cancel"), m_fillPage);
    m_fillOkButton->setDefault(true);
    fillFooter->addWidget(fillBack);
    fillFooter->addStretch(1);
    fillFooter->addWidget(m_fillOkButton);
    fillFooter->addWidget(fillCancel);
    m_fillLayout->addLayout(fillFooter);

    connect(m_fillOkButton, &QPushButton::clicked, this, &TemplateFlowDialog::acceptFill);
    connect(fillBack, &QPushButton::clicked, this, &TemplateFlowDialog::backFromFill);
    connect(fillCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_saveAsPreset, &QCheckBox::toggled, this, &TemplateFlowDialog::updateFillOkState);
    connect(m_presetName, &QLineEdit::textChanged, this, &TemplateFlowDialog::updateFillOkState);

    m_stack->addWidget(m_fillPage);

    if (m_templates)
        connect(m_templates, &TemplateStore::changed, this, &TemplateFlowDialog::reloadBrowse);

    reloadBrowse();
}

bool TemplateFlowDialog::run()
{
    const bool empty = !m_templates || m_templates->templates().isEmpty();
    if (empty) {
        startNewTemplate(true);
        return exec() == QDialog::Accepted;
    }
    m_firstTimeCreate = false;
    showPage(Page::Browse);
    return exec() == QDialog::Accepted;
}

QString TemplateFlowDialog::resultArguments() const
{
    QMap<QString, QString> values;
    for (auto it = m_edits.cbegin(); it != m_edits.cend(); ++it)
        values.insert(it.key(), it.value()->text());
    QSet<QString> flags;
    for (auto it = m_flags.cbegin(); it != m_flags.cend(); ++it) {
        if (it.value()->isChecked())
            flags.insert(it.key());
    }
    return TemplateEngine::expand(m_fillPattern, values, flags, m_quoting);
}

bool TemplateFlowDialog::saveAsPresetRequested() const
{
    return m_saveAsPreset->isChecked() && !presetName().isEmpty();
}

QString TemplateFlowDialog::presetName() const
{
    return m_presetName->text().trimmed();
}

void TemplateFlowDialog::showPage(Page page)
{
    switch (page) {
    case Page::Browse:
        setWindowTitle(QStringLiteral("Use Template"));
        m_stack->setCurrentWidget(m_browsePage);
        break;
    case Page::Edit:
        setWindowTitle(m_editExceptId.isEmpty() ? QStringLiteral("Add Template") : QStringLiteral("Edit Template"));
        m_stack->setCurrentWidget(m_editPage);
        m_nameEdit->setFocus();
        break;
    case Page::Fill: {
        const ArgTemplate templ = selectedTemplate();
        setWindowTitle(templ.name.isEmpty() ? QStringLiteral("Use Template") : templ.name);
        m_stack->setCurrentWidget(m_fillPage);
        break;
    }
    }
}

void TemplateFlowDialog::reloadBrowse()
{
    const QString currentId = selectedId();
    m_list->clear();
    if (!m_templates)
        return;

    QListWidgetItem *select = nullptr;
    for (const ArgTemplate &templ : m_templates->templates()) {
        auto *item = new QListWidgetItem(templ.name, m_list);
        item->setData(kIdRole, templ.id);
        item->setToolTip(templ.pattern);
        if (templ.id == currentId)
            select = item;
    }
    if (!select && m_list->count() > 0)
        select = m_list->item(0);
    if (select)
        m_list->setCurrentItem(select);
    updateBrowseButtons();
}

void TemplateFlowDialog::updateBrowseButtons()
{
    const ArgTemplate templ = selectedTemplate();
    const bool hasSelection = !templ.isNull();
    m_duplicateButton->setEnabled(hasSelection);
    m_editButton->setEnabled(hasSelection);
    m_deleteButton->setEnabled(hasSelection);
    m_useButton->setEnabled(hasSelection);
    m_browsePreview->setText(
        hasSelection ? templ.pattern
                     : QStringLiteral("No templates yet. Click \"New\" to create one."));
}

void TemplateFlowDialog::startNewTemplate(bool firstTimeEmpty)
{
    m_firstTimeCreate = firstTimeEmpty;
    m_editExceptId.clear();
    m_nameEdit->clear();
    m_patternEdit->setPlainText(kDefaultPattern);
    // Back stays "Back"; Cancel (always present) aborts the dialog.
    // On first-create there is no Browse page — Back closes like Cancel.
    m_editBackButton->setText(QStringLiteral("Back"));
    m_editBackButton->setVisible(!firstTimeEmpty);
    updateEditValidation();
    showPage(Page::Edit);
}

void TemplateFlowDialog::startEditSelected()
{
    const ArgTemplate templ = selectedTemplate();
    if (templ.isNull())
        return;
    m_firstTimeCreate = false;
    m_editExceptId = templ.id;
    m_nameEdit->setText(templ.name);
    m_patternEdit->setPlainText(templ.pattern);
    m_editBackButton->setText(QStringLiteral("Back"));
    m_editBackButton->setVisible(true);
    updateEditValidation();
    showPage(Page::Edit);
}

void TemplateFlowDialog::duplicateSelected()
{
    const ArgTemplate templ = selectedTemplate();
    if (!m_templates || templ.isNull())
        return;

    const QString newName = uniqueItemName(templ.name, m_templates->templates());
    const QString newId = m_templates->add(newName, templ.pattern);
    if (newId.isEmpty())
        return;

    // reloadBrowse already ran via TemplateStore::changed; keep the clone selected.
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->data(kIdRole).toString() == newId) {
            m_list->setCurrentRow(i);
            break;
        }
    }
}

void TemplateFlowDialog::deleteSelected()
{
    const QString id = selectedId();
    if (!m_templates || id.isEmpty())
        return;
    if (Dialogs::confirmDelete(this, QStringLiteral("Delete this template?")))
        m_templates->remove(id);
}

void TemplateFlowDialog::useSelected()
{
    const ArgTemplate templ = selectedTemplate();
    if (templ.isNull())
        return;
    rebuildFill(templ);
    showPage(Page::Fill);
}

void TemplateFlowDialog::saveEdit()
{
    const QString name = m_nameEdit->text().trimmed();
    const QString pattern = m_patternEdit->toPlainText();
    if (!Dialogs::templateNameError(name, m_editExceptId).isEmpty()
        || pattern.trimmed().isEmpty()
        || !TemplateEngine::looksLikeTemplate(pattern)) {
        updateEditValidation();
        return;
    }

    if (!m_templates)
        return;

    QString id = m_editExceptId;
    bool saved = false;
    if (id.isEmpty()) {
        id = m_templates->add(name, pattern);
        saved = !id.isEmpty();
    } else {
        saved = m_templates->update(id, name, pattern);
    }
    if (!saved) {
        // Validation passed, so the store changed under us (e.g. the template was deleted).
        m_editError->setText(QStringLiteral("The template could not be saved. "
                                            "It may have been deleted or renamed meanwhile."));
        return;
    }

    // Select the saved template in the list.
    reloadBrowse();
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->data(kIdRole).toString() == id) {
            m_list->setCurrentRow(i);
            break;
        }
    }

    if (m_firstTimeCreate) {
        m_firstTimeCreate = false;
        rebuildFill(m_templates->templateById(id));
        showPage(Page::Fill);
        return;
    }
    showPage(Page::Browse);
}

void TemplateFlowDialog::reject()
{
    // Escape / Cancel: abort the entire dialog — no apply, no store writes from this click.
    // Back navigates pages via its own slots; Cancel ≠ Back.
    QDialog::reject();
}

void TemplateFlowDialog::cancelOrBackFromEdit()
{
    if (m_firstTimeCreate) {
        QDialog::reject();
        return;
    }
    showPage(Page::Browse);
}

void TemplateFlowDialog::backFromFill()
{
    showPage(Page::Browse);
}

void TemplateFlowDialog::acceptFill()
{
    if (m_saveAsPreset->isChecked() && !Dialogs::presetNameError(m_presets, presetName()).isEmpty())
        return;
    accept();
}

void TemplateFlowDialog::updateEditValidation()
{
    QString msg = Dialogs::templateNameError(m_nameEdit->text(), m_editExceptId);
    if (msg.isEmpty()) {
        const QString patternText = m_patternEdit->toPlainText();
        if (patternText.trimmed().isEmpty() || !TemplateEngine::looksLikeTemplate(patternText))
            msg = QStringLiteral("Enter a pattern with at least one {placeholder}.");
    }
    m_editError->setText(msg);
    m_editSaveButton->setEnabled(msg.isEmpty());
}

void TemplateFlowDialog::rebuildFill(const ArgTemplate &templ)
{
    clearFillForm();
    m_fillPattern = templ.pattern;
    m_fillPreview->setText(templ.pattern);
    m_saveAsPreset->setChecked(false);
    m_presetName->clear();
    m_presetName->setEnabled(false);

    const QList<Placeholder> placeholders = TemplateEngine::parse(templ.pattern);
    for (const Placeholder &placeholder : placeholders) {
        if (placeholder.kind == Placeholder::Kind::OptionalFlag) {
            auto *box = new QCheckBox(placeholder.name, m_fillPage);
            m_flags.insert(placeholder.name, box);
            m_fillForm->addRow(QString(), box);
        } else {
            auto *edit = new QLineEdit(placeholder.defaultValue, m_fillPage);
            if (placeholder.isSecret)
                Dialogs::installPasswordVisibilityToggle(edit);
            m_edits.insert(placeholder.name, edit);
            m_fillForm->addRow(placeholder.name, edit);
        }
    }
    updateFillOkState();
}

void TemplateFlowDialog::updateFillOkState()
{
    const QString msg = m_saveAsPreset->isChecked() ? Dialogs::presetNameError(m_presets, presetName())
                                                    : QString();
    m_fillError->setText(msg);
    m_fillOkButton->setEnabled(msg.isEmpty());
}

void TemplateFlowDialog::clearFillForm()
{
    m_edits.clear();
    m_flags.clear();
    while (m_fillForm->count() > 0) {
        QLayoutItem *item = m_fillForm->takeAt(0);
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
}

ArgTemplate TemplateFlowDialog::selectedTemplate() const
{
    return m_templates ? m_templates->templateById(selectedId()) : ArgTemplate{};
}

QString TemplateFlowDialog::selectedId() const
{
    if (auto *item = m_list->currentItem())
        return item->data(kIdRole).toString();
    return {};
}

} // namespace ArgPresets::Internal
