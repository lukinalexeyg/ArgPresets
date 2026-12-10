#include "argpresetsdialogs.h"

#include "presetstore.h"
#include "projectpresets.h"
#include "templatestore.h"

#include <coreplugin/icore.h>

#include <utils/theme/theme.h>
#include <utils/utilsicons.h>

#include <QAbstractButton>
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPalette>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSize>
#include <QSizePolicy>
#include <QStyle>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include <functional>

using namespace Core;

namespace ArgPresets::Internal::Dialogs {

static const int kPresetDialogWidth = 720;
// Help dialog: 16:10 initial size, capped to 80% of the screen.
static const int kHelpDialogWidth = 1280;
static const int kHelpDialogHeight = 800;
static const int kIconPx = 28;

void addButtonBoxSpacing(QVBoxLayout *layout)
{
    if (!layout)
        return;
    const int line = layout->parentWidget()
                         ? layout->parentWidget()->fontMetrics().lineSpacing()
                         : 16;
    layout->addSpacing(line);
}

void installPasswordVisibilityToggle(QLineEdit *edit)
{
    if (!edit)
        return;

    edit->setEchoMode(QLineEdit::Password);
    const QIcon hiddenIcon = Utils::Icons::EYE_CLOSED_TOOLBAR.icon();
    const QIcon shownIcon = Utils::Icons::EYE_OPEN_TOOLBAR.icon();
    QAction *toggle = edit->addAction(hiddenIcon, QLineEdit::TrailingPosition);
    toggle->setCheckable(true);
    toggle->setToolTip(QStringLiteral("Show password"));
    QObject::connect(toggle, &QAction::toggled, edit, [edit, toggle, hiddenIcon, shownIcon](bool on) {
        edit->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        toggle->setIcon(on ? shownIcon : hiddenIcon);
        toggle->setToolTip(on ? QStringLiteral("Hide password") : QStringLiteral("Show password"));
    });
}

static QLabel *smallStandardIcon(QWidget *host, QStyle::StandardPixmap which)
{
    auto *icon = new QLabel(host);
    const QPixmap pixmap = host->style()->standardIcon(which).pixmap(QSize(kIconPx, kIconPx));
    icon->setPixmap(pixmap);
    icon->setFixedSize(kIconPx + 4, kIconPx + 4);
    icon->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    return icon;
}

static void forceEnglishStandardButtons(QDialogButtonBox *box)
{
    if (!box)
        return;
    if (QPushButton *b = box->button(QDialogButtonBox::Ok))
        b->setText(QStringLiteral("OK"));
    if (QPushButton *b = box->button(QDialogButtonBox::Cancel))
        b->setText(QStringLiteral("Cancel"));
    if (QPushButton *b = box->button(QDialogButtonBox::Yes))
        b->setText(QStringLiteral("Yes"));
    if (QPushButton *b = box->button(QDialogButtonBox::No))
        b->setText(QStringLiteral("No"));
    if (QPushButton *b = box->button(QDialogButtonBox::Close))
        b->setText(QStringLiteral("Close"));
}

static QDialogButtonBox *okCancelBox(QDialog *dialog)
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    forceEnglishStandardButtons(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

static void execEnglishMessageBox(QWidget *parent,
                                  QMessageBox::Icon icon,
                                  const QString &title,
                                  const QString &text)
{
    QMessageBox box(icon, title, text, QMessageBox::Ok, parent);
    if (auto *buttons = box.findChild<QDialogButtonBox *>())
        forceEnglishStandardButtons(buttons);
    else if (QAbstractButton *ok = box.button(QMessageBox::Ok))
        ok->setText(QStringLiteral("OK"));
    box.exec();
}

static QLabel *errorLabel(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    if (Utils::Theme *theme = Utils::creatorTheme()) {
        QPalette pal = label->palette();
        pal.setColor(QPalette::WindowText, theme->color(Utils::Theme::TextColorError));
        label->setPalette(pal);
    }
    label->setMinimumHeight(label->fontMetrics().lineSpacing());
    return label;
}

static QPlainTextEdit *textArea(QWidget *parent,
                                 const QString &text,
                                 const QString &placeholder,
                                 int lines)
{
    auto *edit = new QPlainTextEdit(parent);
    edit->setPlainText(text);
    edit->setPlaceholderText(placeholder);
    edit->setTabChangesFocus(true);
    edit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    edit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    edit->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    // Expanding so Save/Edit dialogs grow the Arguments field on resize.
    edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    const QFontMetrics fm(edit->font());
    const int h = fm.lineSpacing() * lines
                   + int(edit->document()->documentMargin()) * 2
                   + edit->frameWidth() * 2
                   + 6;
    edit->setMinimumHeight(h);
    return edit;
}

static std::function<void()> makeValidator(QPushButton *ok,
                                          QLabel *error,
                                          std::function<QString()> validate)
{
    return [ok, error, validate = std::move(validate)] {
        const QString msg = validate();
        error->setText(msg);
        if (ok)
            ok->setEnabled(msg.isEmpty());
    };
}

QString presetNameError(ProjectPresets *presets, const QString &name, const QString &exceptId)
{
    if (name.trimmed().isEmpty())
        return QStringLiteral("Preset name cannot be empty.");
    if (presets && presets->isNameTaken(name, exceptId))
        return QStringLiteral("A preset with this name already exists.");
    return {};
}

QString templateNameError(const QString &name, const QString &exceptId)
{
    if (name.trimmed().isEmpty())
        return QStringLiteral("Template name cannot be empty.");
    if (auto *store = PresetStore::instance();
        store && store->templates()->isNameTaken(name, exceptId))
        return QStringLiteral("A template with this name already exists.");
    return {};
}

bool confirmDelete(QWidget *parent, const QString &message)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("Argument Presets"));
    dialog.setModal(true);

    auto *root = new QVBoxLayout(&dialog);
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    row->addWidget(smallStandardIcon(&dialog, QStyle::SP_MessageBoxQuestion), 0, Qt::AlignTop);
    auto *label = new QLabel(message, &dialog);
    label->setWordWrap(true);
    row->addWidget(label, 1);
    root->addLayout(row);
    addButtonBoxSpacing(root);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Yes | QDialogButtonBox::No, &dialog);
    forceEnglishStandardButtons(buttons);
    if (QPushButton *no = buttons->button(QDialogButtonBox::No))
        no->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    root->addWidget(buttons);

    dialog.adjustSize();
    dialog.setFixedSize(dialog.sizeHint().expandedTo(QSize(360, 0)));
    return dialog.exec() == QDialog::Accepted;
}

bool promptPreset(QWidget *parent,
                  ProjectPresets *presets,
                  const QString &title,
                  const QString &nameLabel,
                  const QString &exceptId,
                  QString *name,
                  QString *arguments)
{
    if (!name || !arguments)
        return false;

    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setModal(true);

    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(nameLabel, &dialog));
    auto *nameEdit = new QLineEdit(*name, &dialog);
    layout->addWidget(nameEdit);
    layout->addWidget(new QLabel(QStringLiteral("Arguments:"), &dialog));
    auto *argsEdit = textArea(&dialog, *arguments, {}, 3);
    layout->addWidget(argsEdit, 1);
    auto *error = errorLabel(&dialog);
    layout->addWidget(error);
    addButtonBoxSpacing(layout);
    auto *buttons = okCancelBox(&dialog);
    layout->addWidget(buttons);

    const auto apply = makeValidator(buttons->button(QDialogButtonBox::Ok), error,
                                     [nameEdit, presets, exceptId] {
                                         return presetNameError(presets, nameEdit->text(), exceptId);
                                     });
    QObject::connect(nameEdit, &QLineEdit::textChanged, &dialog, [apply](const QString &) { apply(); });

    dialog.setMinimumWidth(kPresetDialogWidth);
    dialog.setSizeGripEnabled(true);
    apply();
    dialog.adjustSize();
    dialog.resize(kPresetDialogWidth, dialog.sizeHint().height());
    nameEdit->setFocus();

    if (dialog.exec() != QDialog::Accepted)
        return false;
    *name = nameEdit->text().trimmed();
    *arguments = argsEdit->toPlainText();
    return presetNameError(presets, *name, exceptId).isEmpty();
}

static QString helpHtml()
{
    QString html;
    html += QStringLiteral("<h2>") + QStringLiteral("Argument Presets") + QStringLiteral("</h2>");
    html += QStringLiteral("<p>")
            + QStringLiteral("ArgPresets stores named Command line argument presets per project and shows them "
                     "on Projects → Run Settings, next to Command line arguments. Choose a preset to "
                     "apply it to the active Run Configuration. After that, Run / Debug uses the new string.")
            + QStringLiteral("</p>");
    html += QStringLiteral("<p>")
            + QStringLiteral("Named presets also appear as a column in the left-sidebar Project / Kit / Build selector. "
                     "The list always starts with None. Choosing None clears Command line arguments and selects "
                     "(custom) in Run Settings. If there are no named presets, the column still shows None and (custom).")
            + QStringLiteral("</p>");
    html += QStringLiteral("<p><b>") + QStringLiteral("Author:") + QStringLiteral("</b> lukinalexeyg. ")
            + QStringLiteral("Full documentation: <a href=\"https://github.com/lukinalexeyg/ArgPresets#readme\">"
                             "github.com/lukinalexeyg/ArgPresets</a>.</p>");
    html += QStringLiteral("<h3>") + QStringLiteral("Open Run Settings") + QStringLiteral("</h3>");
    html += QStringLiteral("<p>")
            + QStringLiteral("Tools → Argument Presets → Open Run Settings (Alt+Shift+A), or the gear on the "
                     "kit/run selector Argument Presets header. Opens Projects → Run Settings.")
            + QStringLiteral("</p>");
    html += QStringLiteral("<h3>") + QStringLiteral("Tools menu") + QStringLiteral("</h3>");
    html += QStringLiteral("<p>")
            + QStringLiteral("Tools → Argument Presets:")
            + QStringLiteral("</p><ul>");
    html += QStringLiteral("<li>") + QStringLiteral("Open Run Settings") + QStringLiteral("</li>");
    html += QStringLiteral("<li>") + QStringLiteral("Export Presets...") + QStringLiteral("</li>");
    html += QStringLiteral("<li>") + QStringLiteral("Import Presets...") + QStringLiteral("</li>");
    html += QStringLiteral("<li>") + QStringLiteral("Help") + QStringLiteral("</li></ul>");
    html += QStringLiteral("<h3>") + QStringLiteral("Presets") + QStringLiteral("</h3>");
    html += QStringLiteral("<p>")
            + QStringLiteral("The presets row sits next to Command line arguments:")
            + QStringLiteral("</p><ul>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Combo of named presets. Shows (custom) when Arguments does not match a saved preset.")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Save — store the current Command line arguments as a named preset.")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Edit — change the name and arguments of the selected named preset.")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Duplicate — copy the selected named preset with a unique name.")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Delete — remove the selected named preset.")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Export — write this project’s named presets to a JSON file.")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Import — read named presets from a JSON file into this project "
                     "(duplicate names get a numeric suffix).")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Use template — pick or create a template, fill its placeholders, and write the result into Arguments.")
            + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Help — this dialog (also Tools → Argument Presets → Help).")
            + QStringLiteral("</li></ul>");
    html += QStringLiteral("<h3>") + QStringLiteral("Locator") + QStringLiteral("</h3>");
    html += QStringLiteral("<p>")
            + QStringLiteral("Press Ctrl+K and type ap followed by a space to list this project’s named presets "
                     "(the filter is not included in default locator search). Type more text to filter by "
                     "preset name. Enter applies the selected preset to Command line arguments of the active "
                     "Run Configuration. Choose None to clear arguments.")
            + QStringLiteral("</p>");
    html += QStringLiteral("<h3>") + QStringLiteral("Templates") + QStringLiteral("</h3>");
    html += QStringLiteral("<p>")
            + QStringLiteral("A template is a pattern with {placeholders}, not a finished argument line. "
                     "Use template opens the Use Template dialog. If there are no templates, it jumps to "
                     "Add Template. Otherwise the browse page lists them; the footer is New, Duplicate, "
                     "Edit, Delete, Use, Cancel. Duplicate clones the selected name and pattern with a "
                     "unique name (name (2)). Use fills placeholders; the result can be applied and "
                     "optionally saved as a preset.")
            + QStringLiteral("</p>");
    html += QStringLiteral(
        "<pre>--api-host {host=localhost} --api-user {user} --api-password {password} {?--test}</pre><ul>");
    html += QStringLiteral("<li><code>{name}</code> — ") + QStringLiteral("text field") + QStringLiteral("</li>");
    html += QStringLiteral("<li><code>{name=default}</code> — ")
            + QStringLiteral("text field with a default value") + QStringLiteral("</li>");
    html += QStringLiteral("<li><code>{?--flag}</code> — ")
            + QStringLiteral("checkbox; inserts the flag when checked") + QStringLiteral("</li>");
    html += QStringLiteral("<li>")
            + QStringLiteral("Placeholder names containing password, passwd, secret, or token use a hidden field "
                     "with an eye button to show or hide the value.")
            + QStringLiteral("</li><li>")
            + QStringLiteral("A name used more than once gets a single field and is replaced everywhere.")
            + QStringLiteral("</li><li>")
            + QStringLiteral("Text values are quoted automatically for the OS of the run device: "
                     "double quotes on Windows (embedded quotes become \\\"), single quotes on Linux and macOS. "
                     "Values without spaces or special characters, and flags, are inserted unchanged. "
                     "If the pattern already quotes a placeholder (\"{path}\"), its quotes are kept and the "
                     "value is only escaped.")
            + QStringLiteral("</li></ul>");
    html += QStringLiteral("<h3>") + QStringLiteral("Export / Import") + QStringLiteral("</h3>");
    html += QStringLiteral("<p>")
            + QStringLiteral("Use Export / Import on the Projects → Run Settings presets row (next to Save / Edit / "
                     "Duplicate / Delete), or the same commands under Tools → Argument Presets. "
                     "Export writes named presets to a JSON array of objects with name and arguments only "
                     "(no ids). Import merges a JSON file into the current project and always assigns new "
                     "ids; any id field in an old export file is ignored. Duplicate names get a numeric suffix. "
                     "Files larger than 1 MB are rejected. "
                     "On the Run Settings presets row, Export is enabled when at least one named preset exists. "
                     "Under Tools → Argument Presets, Export is enabled when a project is open; if there are "
                     "no named presets it shows “Nothing to export”.")
            + QStringLiteral("</p>");
    html += QStringLiteral(
        "<pre>[\n"
        "    {\n"
        "        \"name\": \"prod\",\n"
        "        \"arguments\": \"--api-host api\"\n"
        "    }\n"
        "]</pre>");
    html += QStringLiteral("<h3>") + QStringLiteral("Storage") + QStringLiteral("</h3>");
    html += QStringLiteral("<p>")
            + QStringLiteral("Presets are stored per project in the Qt Creator .user file (Project named settings, "
                     "key ArgPresets). They are not shared through git unless you commit the .user file. "
                     "Older projects that still have a snippets list are migrated on load.")
            + QStringLiteral("</p><p>")
            + QStringLiteral("Templates are global (Qt Creator user settings, ArgPresets group). "
                     "Passwords in presets and filled arguments are stored in plain text, the same as "
                     "Qt Creator’s Arguments field.")
            + QStringLiteral("</p>");
    return html;
}

void showInformation(QWidget *parent, const QString &title, const QString &text)
{
    execEnglishMessageBox(parent, QMessageBox::Information, title, text);
}

void showWarning(QWidget *parent, const QString &title, const QString &text)
{
    execEnglishMessageBox(parent, QMessageBox::Warning, title, text);
}

void showHelp(QWidget *parent)
{
    QWidget *host = parent ? parent : ICore::dialogParent();
    QDialog dialog(host);
    dialog.setWindowTitle(QStringLiteral("Argument Presets Help"));
    dialog.setModal(true);
    dialog.setMinimumWidth(560);

    auto *layout = new QVBoxLayout(&dialog);
    auto *browser = new QTextBrowser(&dialog);
    browser->setOpenExternalLinks(true);
    browser->setHtml(helpHtml());
    layout->addWidget(browser, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    forceEnglishStandardButtons(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(buttons);

    QSize size(kHelpDialogWidth, kHelpDialogHeight);
    QScreen *screen = host && host->screen() ? host->screen() : QGuiApplication::primaryScreen();
    if (screen) {
        const QSize available = screen->availableGeometry().size();
        size = size.boundedTo(QSize(available.width() * 8 / 10, available.height() * 8 / 10));
    }
    dialog.resize(size.expandedTo(dialog.minimumSize()));
    dialog.exec();
}

} // namespace ArgPresets::Internal::Dialogs
