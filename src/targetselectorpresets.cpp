#include "targetselectorpresets.h"

#include "argpresetsactions.h"
#include "argpresetsaspect.h"
#include "argpresetsconstants.h"
#include "presetcontroller.h"
#include "presetstore.h"
#include "targetselectorlayout.h"

#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/actionmanager/command.h>

#include <projectexplorer/project.h>
#include <projectexplorer/projectexplorer.h>
#include <projectexplorer/projectmanager.h>
#include <projectexplorer/runconfiguration.h>
#include <projectexplorer/runconfigurationaspects.h>
#include <projectexplorer/target.h>

#include <utils/stylehelper.h>
#include <utils/widgets.h>
#include <utils/theme/theme.h>
#include <utils/utilsicons.h>

#include <QApplication>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAction>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QItemDelegate>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QPalette>
#include <QSizePolicy>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

using namespace ProjectExplorer;
using namespace Utils;
using namespace ArgPresets::Internal::SelectorLayout;

namespace ArgPresets::Internal {

const int kCustomRole = Qt::UserRole + 1;

static QListWidgetItem *makeSelectorItem(const QString &text,
                                        const QString &id = {},
                                        bool custom = false)
{
    auto *item = new QListWidgetItem(text);
    item->setData(Qt::UserRole, id);
    if (custom)
        item->setData(kCustomRole, true);
    item->setSizeHint(QSize(kMinColumnWidth, kRowHeight));
    return item;
}

// Toolbar fill matching a single-row StyledBar. No border of its own: when the
// gear sits on the Argument Presets title, that StyledBar's CE_ToolBar edge is
// the line, and this host must not cover the title's bottom pixel.
class OpenRunSettingsHost final : public QWidget
{
public:
    explicit OpenRunSettingsHost(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        if (creatorTheme()->flag(Theme::FlatToolBars)) {
            painter.fillRect(rect(), StyleHelper::toolbarBaseColor());
            return;
        }
        const QPoint offset = window()->mapToGlobal(rect().topLeft()) - mapToGlobal(rect().topLeft());
        StyleHelper::horizontalGradient(&painter, QRect(offset, window()->size()), rect(), false);
    }
};

class PresetListWidget final : public QListWidget
{
public:
    explicit PresetListWidget(QWidget *parent = nullptr)
        : QListWidget(parent)
    {}

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Left) {
            focusPreviousChild();
            return;
        }
        if (event->key() == Qt::Key_Right) {
            focusNextChild();
            return;
        }
        QListWidget::keyPressEvent(event);
    }
};

class PresetSelectorDelegate final : public QItemDelegate
{
public:
    explicit PresetSelectorDelegate(QListWidget *view)
        : QItemDelegate(view)
        , m_view(view)
    {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(m_view ? m_view->size().width() : kMinColumnWidth, kRowHeight);
    }

    void paint(QPainter *painter,
               const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        // Keep clipping on. QtC's TargetSelectorDelegate disables it for the
        // non-flat gradient chrome; with FlatToolBars we only fillRect, and
        // unclipped paint lets the last row draw outside the list background
        // when the viewport is even slightly short.
        painter->setClipRect(option.rect, Qt::IntersectClip);

        QColor textColor = creatorColor(Theme::MiniProjectTargetSelectorTextColor);
        if (option.state & QStyle::State_Selected) {
            // Always Active highlight. Focus often moves to kit/run lists right
            // after the popup opens; Inactive (palette.dark) then looks like a
            // different selection style (screenshot 1 → 2 flicker).
            const QColor color = option.palette.color(QPalette::Active, QPalette::Highlight);
            textColor = option.palette.color(QPalette::Active, QPalette::HighlightedText);
            painter->fillRect(option.rect, color);
        }

        QFontMetrics fm(option.font);
        const QString text = index.data(Qt::DisplayRole).toString();
        painter->setPen(textColor);
        const QString elided = fm.elidedText(text, Qt::ElideMiddle,
                                             option.rect.width() - 2 * kListTextPad);
        painter->drawText(option.rect.left() + kListTextPad,
                          option.rect.top() + (option.rect.height() - fm.height()) / 2 + fm.ascent(),
                          elided);
        painter->restore();
    }

private:
    QListWidget *m_view = nullptr;
};

void TargetSelectorPresets::install(QObject *parent)
{
    auto *hook = new TargetSelectorPresets(parent);
    hook->attach();
}

TargetSelectorPresets::TargetSelectorPresets(QObject *parent)
    : QObject(parent)
{}

TargetSelectorPresets::~TargetSelectorPresets()
{
    if (m_selector)
        m_selector->removeEventFilter(this);
    delete m_openRunSettingsBar;
    delete m_title;
    delete m_list;
}

// ProjectExplorerPlugin::targetSelector() was removed in Qt Creator 21.
// Internal::targetSelector() is not exported from ProjectExplorer.dll.
static QWidget *miniProjectTargetSelector()
{
    const QList<QWidget *> widgets = QApplication::allWidgets();
    for (QWidget *widget : widgets) {
        if (qstrcmp(widget->metaObject()->className(),
                    "ProjectExplorer::Internal::MiniProjectTargetSelector") == 0)
            return widget;
    }
    return nullptr;
}

void TargetSelectorPresets::attach()
{
    QWidget *selector = miniProjectTargetSelector();
    if (!selector) {
        if (m_attachRetries < kAttachRetryLimit) {
            ++m_attachRetries;
            QTimer::singleShot(kAttachRetryMs, this, [this] { attach(); });
        } else {
            qCWarning(argPresetsLog)
                << "MiniProjectTargetSelector not found after" << kAttachRetryLimit
                << "attempts; the Argument Presets column in the kit selector is disabled.";
        }
        return;
    }
    if (m_selector == selector)
        return;

    if (m_selector)
        m_selector->removeEventFilter(this);

    m_selector = selector;
    m_selector->installEventFilter(this);
    createWidgets();
    bindStartupProject();

    if (auto *store = PresetStore::instance()) {
        connect(store, &PresetStore::presetsChanged, this, [this](Project *project) {
            if (project == m_project)
                reload();
        });
        connect(store, &PresetStore::startupProjectChanged, this, &TargetSelectorPresets::reload);
    }
    connect(ProjectManager::instance(),
            &ProjectManager::startupProjectChanged,
            this,
            [this](Project *) {
                bindStartupProject();
                reload();
            });

    reload();
}

void TargetSelectorPresets::createWidgets()
{
    if (!m_selector || m_title)
        return;

    m_title = new StyledBar(m_selector);
    m_title->setObjectName(QLatin1String(Constants::TARGET_SELECTOR_TITLE));
    m_title->setSingleRow(true);
    auto *toolLayout = new QHBoxLayout(m_title);
    toolLayout->setContentsMargins(kHeaderLeftPad, 0, StyleHelper::navigationWidgetHeight(), 0);
    toolLayout->setSpacing(0);

    m_titleLabel = new QLabel(QStringLiteral("Argument Presets"));
    QFont f = m_titleLabel->font();
    f.setBold(true);
    m_titleLabel->setFont(f);
    toolLayout->addWidget(m_titleLabel, 1);

    m_title->ensurePolished(); // ManhattanStyle pins single-row bars to nav height
    m_title->setFixedHeight(defaultTitleHeight(m_selector, injectedWidgets()));
    m_title->hide();

    m_list = new PresetListWidget(m_selector);
    m_list->setObjectName(QLatin1String(Constants::TARGET_SELECTOR_LIST));
    m_list->setFocusPolicy(Qt::WheelFocus);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_list->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
    m_list->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_list->setAlternatingRowColors(false);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setAttribute(Qt::WA_MacShowFocusRect, false);
    m_list->setUniformItemSizes(true);
    m_list->setItemDelegate(new PresetSelectorDelegate(m_list));
    m_list->setToolTip(
        QStringLiteral("Choose None to clear Command line arguments, or a named preset to apply it."));

    // Stabilize selection colors when the list loses focus to kit/run siblings.
    QPalette pal = m_list->palette();
    const QColor highlight = pal.color(QPalette::Active, QPalette::Highlight);
    const QColor highlightedText = pal.color(QPalette::Active, QPalette::HighlightedText);
    pal.setColor(QPalette::Inactive, QPalette::Highlight, highlight);
    pal.setColor(QPalette::Inactive, QPalette::HighlightedText, highlightedText);
    pal.setColor(QPalette::Active, QPalette::Dark, highlight);
    pal.setColor(QPalette::Inactive, QPalette::Dark, highlight);
    m_list->setPalette(pal);

    const QColor bgColor = creatorColor(Theme::MiniProjectTargetSelectorBackgroundColor);
    const QString bgColorName = creatorTheme()->flag(Theme::FlatToolBars)
                                    ? bgColor.lighter(120).name()
                                    : bgColor.name();
    // Background only — avoid ::item stylesheet rules (they change view metrics).
    m_list->setStyleSheet(
        QString::fromLatin1("QAbstractItemView { background: %1; border-style: none; }")
            .arg(bgColorName));
    m_list->hide();

    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        if (m_updating || !item)
            return;
        applyCurrentItem();
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
        if (m_selector)
            m_selector->hide();
    });

    createOpenRunSettingsButton();
}

void TargetSelectorPresets::createOpenRunSettingsButton()
{
    if (!m_selector || m_openRunSettingsBar)
        return;

    m_openRunSettingsBar = new OpenRunSettingsHost(m_selector);
    m_openRunSettingsBar->setObjectName(QLatin1String(Constants::TARGET_SELECTOR_OPEN_RUN_SETTINGS));
    auto *barLayout = new QHBoxLayout(m_openRunSettingsBar);
    barLayout->setContentsMargins(0, 0, kHeaderButtonRightMargin, 0);
    barLayout->setSpacing(0);

    m_openRunSettingsButton = new QToolButton(m_openRunSettingsBar);
    m_openRunSettingsButton->setAutoRaise(true);
    m_openRunSettingsButton->setFocusPolicy(Qt::NoFocus);
    m_openRunSettingsButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_openRunSettingsButton->setIcon(Icons::SETTINGS_TOOLBAR.icon());

    QString tip = QStringLiteral("Open Run Settings");
    if (Core::Command *cmd = Core::ActionManager::command(Constants::ACTION_OPEN_RUN_SETTINGS))
        tip = cmd->stringWithAppendedShortcut(tip);
    m_openRunSettingsButton->setToolTip(tip);

    barLayout->addWidget(m_openRunSettingsButton);
    m_openRunSettingsBar->ensurePolished();
    m_openRunSettingsBar->setFixedHeight(defaultTitleHeight(m_selector, injectedWidgets()));
    m_openRunSettingsBar->hide();

    connect(m_openRunSettingsButton, &QToolButton::clicked, this,
            &TargetSelectorPresets::openRunSettings);
}

void TargetSelectorPresets::openRunSettings()
{
    if (m_selector)
        m_selector->hide();
    if (Core::Command *cmd = Core::ActionManager::command(Constants::ACTION_OPEN_RUN_SETTINGS)) {
        if (QAction *action = cmd->action()) {
            action->trigger();
            return;
        }
    }
    Actions::showRunSettings();
}

void TargetSelectorPresets::bindStartupProject()
{
    if (m_project)
        disconnect(m_project, nullptr, this, nullptr);
    if (m_target)
        disconnect(m_target, nullptr, this, nullptr);
    if (m_args)
        disconnect(m_args, nullptr, this, nullptr);

    m_project = ProjectManager::startupProject();
    m_target = m_project ? m_project->activeTarget() : nullptr;
    RunConfiguration *rc = m_project ? m_project->activeRunConfiguration() : nullptr;
    m_args = rc ? rc->aspect<ArgumentsAspect>() : nullptr;

    if (m_project) {
        connect(m_project, &Project::activeTargetChanged, this, [this](Target *) {
            bindStartupProject();
            reload();
        });
        connect(m_project, &Project::activeBuildConfigurationChanged, this, [this](BuildConfiguration *) {
            bindStartupProject();
            reload();
        });
    }
    if (m_target) {
        connect(m_target, &Target::activeRunConfigurationChanged, this, [this](RunConfiguration *) {
            bindStartupProject();
            reload();
        });
        connect(m_target, &Target::activeBuildConfigurationChanged, this, [this](BuildConfiguration *) {
            bindStartupProject();
            reload();
        });
    }
    if (m_args)
        connect(m_args, &BaseAspect::changed, this, &TargetSelectorPresets::reload);
}

ArgumentsAspect *TargetSelectorPresets::currentArguments() const
{
    return m_args;
}

SelectorLayout::InjectedWidgets TargetSelectorPresets::injectedWidgets() const
{
    InjectedWidgets w;
    w.title = m_title;
    w.list = m_list;
    w.openRunSettingsBar = m_openRunSettingsBar;
    w.titleLabel = m_titleLabel;
    w.openRunSettingsButton = m_openRunSettingsButton;
    return w;
}

void TargetSelectorPresets::reload()
{
    if (!m_list)
        return;

    m_updating = true;

    QString previousId;
    if (QListWidgetItem *prev = m_list->currentItem())
        previousId = prev->data(Qt::UserRole).toString();

    m_list->clear();

    auto *store = PresetStore::instance();
    const QList<Preset> presets = store ? store->presetsSortedByName(m_project)
                                        : QList<Preset>{};
    auto *args = currentArguments();
    const QString current = args ? args->unexpandedArguments() : QString();

    // None always first. Named presets are already sorted by name; (custom) is
    // only inserted when there are none, immediately after None.
    {
        auto *noneItem = makeSelectorItem(QStringLiteral("None"));
        noneItem->setToolTip(QStringLiteral("No arguments"));
        m_list->addItem(noneItem);
    }

    // With no named presets the column stays visible: None + (custom).
    if (presets.isEmpty()) {
        auto *customItem = makeSelectorItem(QStringLiteral("(custom)"), {}, true);
        customItem->setToolTip(QStringLiteral("Leave arguments unchanged"));
        m_list->addItem(customItem);
    }

    for (const Preset &preset : presets) {
        auto *item = makeSelectorItem(preset.name, preset.id);
        item->setToolTip(preset.arguments);
        m_list->addItem(item);
    }

    const QString selectId = PresetController(args, m_project, store)
                                 .selectionIdFor(previousId, current);
    int select = 0;
    if (!selectId.isEmpty()) {
        for (int row = 0; row < m_list->count(); ++row) {
            if (m_list->item(row)->data(Qt::UserRole).toString() == selectId) {
                select = row;
                break;
            }
        }
    }

    m_list->setCurrentRow(select);
    m_updating = false;
    layoutColumn();
}

void TargetSelectorPresets::hideColumn()
{
    if (m_title)
        m_title->hide();
    if (m_list)
        m_list->hide();
    if (m_openRunSettingsBar)
        m_openRunSettingsBar->hide();
}

void TargetSelectorPresets::layoutColumn()
{
    if (!m_selector || !m_title || !m_list || m_layouting)
        return;

    m_layouting = true;

    const InjectedWidgets injected = injectedWidgets();
    ColumnGeometry geo;
    if (!computeColumnGeometry(m_selector, injected, &geo)) {
        // No usable anchor yet (Show before QtC doLayout finished, or empty).
        // Stay hidden; Resize / LayoutRequest / deferred Show retry will retry.
        hideColumn();
        m_layouting = false;
        return;
    }

    const int colW = columnWidth(injected);
    // listBottom = popup client bottom (height - kPopupBottomInset).
    // Before: inset 9 left a dead empty band under the list frame.
    const int listBottom = m_selector->height() - kPopupBottomInset;
    geo.titleH = qMax(geo.titleH, defaultTitleHeight(m_selector, injected));
    // Title stays above the list; list fills down to the popup client bottom.
    if (geo.listY < geo.titleY + geo.titleH)
        geo.listY = geo.titleY + geo.titleH;
    geo.listH = qMax(kRowHeight, listBottom - geo.listY);
    // listH is the static visible viewport — never count*rowHeight.
    // ScrollBarAsNeeded shows a bar when items exceed this height.

    m_title->ensurePolished();
    m_title->setFixedHeight(geo.titleH);
    m_title->setGeometry(geo.x, geo.titleY, colW, geo.titleH);
    m_list->setGeometry(geo.x, geo.listY, colW, geo.listH);

    m_title->show();
    m_list->show();
    m_title->raise();
    m_list->raise();

    // Grow width for our column only. Do not grow popup height to fit presets
    // (that pushed the list past the visible area and hid the scrollbar).
    const int neededW = geo.x + colW + kPopupChrome;
    if (m_selector->width() < neededW)
        m_selector->resize(neededW, m_selector->height());

    layoutHeaderButton();
    m_layouting = false;
}

void TargetSelectorPresets::layoutHeaderButton()
{
    if (!m_selector || !m_openRunSettingsBar)
        return;

    if (m_openRunSettingsButton) {
        auto *store = PresetStore::instance();
        m_openRunSettingsButton->setEnabled(store && store->startupProject());
    }

    const InjectedWidgets injected = injectedWidgets();
    int barH = defaultTitleHeight(m_selector, injected);
    int y = kPopupChrome;
    if (m_title && m_title->isVisibleTo(m_selector)) {
        barH = qMax(barH, m_title->height());
        // Gear shares the presets title row. Align tops so one bar is drawn.
        if (qAbs(m_title->y() - y) < kHeaderOverlapSlop)
            y = m_title->y();
    }

    m_openRunSettingsBar->ensurePolished();
    const int w = qMax(m_openRunSettingsBar->sizeHint().width(), barH);
    const int x = qMax(0, m_selector->width() - w - kPopupChrome);
    const bool sameRow = m_title && m_title->isVisibleTo(m_selector)
                         && qAbs(m_title->y() - y) < kHeaderOverlapSlop;
    // Keep the StyledBar under the gear. Its CE_ToolBar bottom edge is the
    // underline; shortening the bar to the icon's left edge breaks that line.
    // Only grow to cover an icon that already sits on the title's right end.
    if (sameRow && m_title->x() < x + w) {
        const int titleRight = m_title->x() + m_title->width();
        const int gearRight = x + w;
        if (x <= titleRight + kHeaderOverlapSlop && titleRight < gearRight)
            m_title->resize(gearRight - m_title->x(), m_title->height());
    }
    const bool onTitle = sameRow && m_title->x() < x + w
                         && m_title->x() + m_title->width() > x;
    // The host is opaque. Full height would cover the title's bottom pixel
    // and hide the line. Leave that pixel to ManhattanStyle CE_ToolBar.
    const int hostH = onTitle ? qMax(1, m_title->height() - 1) : barH;
    m_openRunSettingsBar->setFixedHeight(hostH);
    m_openRunSettingsBar->setGeometry(x, y, w, hostH);
    m_openRunSettingsBar->show();
    m_openRunSettingsBar->raise();

    if (auto *lay = m_title ? qobject_cast<QHBoxLayout *>(m_title->layout()) : nullptr) {
        const bool summaryOnly = sameRow && !findAnyListAnchor(m_selector, injected);
        const int left = summaryOnly ? kHeaderLeftPadWide : kHeaderLeftPad;
        const int right = onTitle
                              ? qMax(kHeaderRightPad, m_title->x() + m_title->width() - x)
                              : kHeaderRightPad;
        lay->setContentsMargins(left, 0, right, 0);
    }
}

void TargetSelectorPresets::applyCurrentItem()
{
    if (!m_list)
        return;
    QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    // (custom) row (no named presets): leave Arguments as they are.
    if (item->data(kCustomRole).toBool())
        return;

    auto *args = currentArguments();
    if (!args)
        return;

    PresetController controller(args, m_project);

    // None: (custom) on the Run Settings combo and clear Command line arguments.
    if (item->data(Qt::UserRole).toString().isEmpty()) {
        if (auto *container = args->container()) {
            if (auto *aspect = container->aspect<ArgPresetsAspect>())
                aspect->selectCustomAndClearArguments();
            else
                controller.applyNone();
        } else {
            controller.applyNone();
        }
        m_updating = true;
        m_list->setCurrentRow(0);
        m_updating = false;
        return;
    }

    controller.applyPreset(item->data(Qt::UserRole).toString());
}

bool TargetSelectorPresets::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_selector) {
        switch (event->type()) {
        case QEvent::Show:
            // Prefer immediate layout; if QtC has not finished doLayout yet,
            // layoutColumn hides and we retry once after the event loop turn.
            bindStartupProject();
            reload();
            if (m_list && !m_list->isVisibleTo(m_selector)) {
                QTimer::singleShot(0, this, [this] {
                    if (m_selector && m_selector->isVisible())
                        layoutColumn();
                });
            }
            break;
        case QEvent::Resize:
        case QEvent::LayoutRequest:
            layoutColumn();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace ArgPresets::Internal
