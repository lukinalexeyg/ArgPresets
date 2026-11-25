#include "targetselectorlayout.h"

#include <coreplugin/icore.h>

#include <utils/stylehelper.h>

#include <QAbstractItemView>
#include <QFontMetrics>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QStyle>
#include <QToolButton>
#include <QWidget>

namespace ArgPresets::Internal::SelectorLayout {

bool isInjectedWidget(const QWidget *widget, const InjectedWidgets &injected)
{
    return widget == injected.title
        || widget == injected.list
        || widget == injected.openRunSettingsBar
        || widget == injected.titleLabel
        || widget == injected.openRunSettingsButton;
}

static bool isKitRunListView(const QWidget *view)
{
    if (!view)
        return false;
    // Qt Creator 20 MiniProjectTargetSelector: kit / build / deploy / run
    // lists are Internal::GenericListWidget. Project list is ProjectListView.
    const QByteArray cls = view->metaObject()->className();
    return cls.contains("GenericListWidget");
}

static bool isUsableListView(QAbstractItemView *view,
                             QWidget *selector,
                             const InjectedWidgets &injected)
{
    if (!view || isInjectedWidget(view, injected))
        return false;
    // QtC sets kit/build/deploy/run views invisible when a project has only
    // one of that kind. isVisibleTo(selector) is false then even if the
    // popup itself is still hidden.
    if (!view->isVisibleTo(selector))
        return false;
    if (view->width() <= 0 || view->height() <= 0)
        return false;
    return true;
}

static QWidget *rightmostMatchingList(QWidget *selector,
                                      const InjectedWidgets &injected,
                                      bool kitRunOnly)
{
    if (!selector)
        return nullptr;

    QWidget *rightmost = nullptr;
    int maxRight = -1;
    const QList<QAbstractItemView *> views
        = selector->findChildren<QAbstractItemView *>(QString(), Qt::FindDirectChildrenOnly);
    for (QAbstractItemView *view : views) {
        if (!isUsableListView(view, selector, injected))
            continue;
        if (kitRunOnly && !isKitRunListView(view))
            continue;
        const int right = view->x() + view->width();
        if (right > maxRight) {
            maxRight = right;
            rightmost = view;
        }
    }
    return rightmost;
}

QWidget *findKitRunListAnchor(QWidget *selector, const InjectedWidgets &injected)
{
    return rightmostMatchingList(selector, injected, /*kitRunOnly=*/true);
}

QWidget *findAnyListAnchor(QWidget *selector, const InjectedWidgets &injected)
{
    return rightmostMatchingList(selector, injected, /*kitRunOnly=*/false);
}

static int visibleContentRight(QWidget *selector, const InjectedWidgets &injected)
{
    int contentRight = 0;
    const QList<QWidget *> siblings
        = selector->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget *child : siblings) {
        if (!child || isInjectedWidget(child, injected))
            continue;
        if (!child->isVisibleTo(selector))
            continue;
        if (child->width() <= 0 || child->height() <= 0)
            continue;
        contentRight = qMax(contentRight, child->x() + child->width());
    }
    return contentRight;
}

static void titleGeometryForAnchor(QWidget *selector,
                                   const InjectedWidgets &injected,
                                   QWidget *anchor,
                                   int *titleY,
                                   int *titleH)
{
    *titleH = defaultTitleHeight(selector, injected);
    *titleY = qMax(0, anchor->y() - *titleH);

    const QList<QWidget *> siblings
        = selector->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    int bestTitleY = -1;
    for (QWidget *child : siblings) {
        if (!child || isInjectedWidget(child, injected))
            continue;
        if (qobject_cast<QAbstractItemView *>(child) || qobject_cast<QLabel *>(child))
            continue;
        if (!child->isVisibleTo(selector))
            continue;
        if (qAbs(child->x() - anchor->x()) > kAnchorXSlop)
            continue;
        if (child->y() >= anchor->y())
            continue;
        if (child->y() >= bestTitleY) {
            bestTitleY = child->y();
            *titleY = child->y();
            *titleH = qMax(child->height(), defaultTitleHeight(selector, injected));
        }
    }
}

bool computeColumnGeometry(QWidget *selector,
                           const InjectedWidgets &injected,
                           ColumnGeometry *out)
{
    if (!selector || !out)
        return false;

    // Prefer kit/run GenericListWidget; otherwise any visible list (e.g. when
    // only the project list is shown). Both are real QtC layout anchors.
    QWidget *anchor = findKitRunListAnchor(selector, injected);
    if (!anchor)
        anchor = findAnyListAnchor(selector, injected);

    // Visible client bottom of the selector popup. List must reach this —
    // do not leave a dead strip between the list frame and the popup edge.
    const int visibleBottom = selector->height() - kPopupBottomInset;

    if (anchor) {
        out->summaryOnly = false;
        out->x = anchor->x() + anchor->width() + kSelectorGap;
        out->listY = anchor->y();
        titleGeometryForAnchor(selector, injected, anchor, &out->titleY, &out->titleH);
        // Fill to the popup client bottom (same edge layoutColumn uses).
        out->listH = qMax(kRowHeight, visibleBottom - out->listY);
        return true;
    }

    // Summary-only popup: QtC hid every list (count == 1 for each kind) and
    // shows m_summaryLabel (+ optional KitAreaWidget). Place beside that
    // content — this is the same mode that worked before isolation.
    const int contentRight = visibleContentRight(selector, injected);
    if (contentRight <= 0)
        return false; // not laid out yet, or nothing to attach to

    out->summaryOnly = true;
    out->titleH = defaultTitleHeight(selector, injected);
    out->titleY = kPopupChrome;
    out->x = contentRight + kSelectorGap;
    out->listY = out->titleY + out->titleH;
    // Viewport = remaining popup height. Scroll if presets exceed it.
    out->listH = qMax(kRowHeight, visibleBottom - out->listY);
    return true;
}

int siblingTitleBarHeight(QWidget *selector, const InjectedWidgets &injected)
{
    if (!selector)
        return 0;

    // QtC's Kit/Build/Deploy/Run titles are StyledBars from createTitleLabel.
    // StyledBar is not a Q_OBJECT type, so findChildren<StyledBar*> does not
    // compile; identify them via the panelwidget_singlerow property.
    int best = 0;
    const QList<QWidget *> siblings
        = selector->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget *child : siblings) {
        if (!child || isInjectedWidget(child, injected))
            continue;
        if (!child->property(Utils::StyleHelper::C_PANEL_WIDGET_SINGLE_ROW).toBool())
            continue;
        if (qobject_cast<QAbstractItemView *>(child) || qobject_cast<QLabel *>(child))
            continue;
        best = qMax(best, qMax(child->minimumHeight(), child->height()));
    }
    return best;
}

int defaultTitleHeight(QWidget *selector, const InjectedWidgets &injected)
{
    // Do not use our StyledBar/QLabel sizeHint: the HBox reports only the
    // label height (~font height) and would shrink the row below Kit/Run titles.
    int height = siblingTitleBarHeight(selector, injected);

    const int nav = Utils::StyleHelper::navigationWidgetHeight();
    int formula = nav;
    if (auto *label = qobject_cast<QLabel *>(injected.titleLabel))
        formula = qMax(formula, label->fontMetrics().height() + kTitleBarFontPadding);
    height = qMax(height, formula);

    if (auto *button = qobject_cast<QToolButton *>(injected.openRunSettingsButton)) {
        const int btnH = button->sizeHint().height();
        if (btnH > 0)
            height = qMax(height, btnH);
    }
    return height;
}

int headerComfortWidth(const InjectedWidgets &injected)
{
    int labelW = 0;
    if (auto *label = qobject_cast<QLabel *>(injected.titleLabel)) {
        QFontMetrics fm(label->font());
        labelW = qMax(label->sizeHint().width(), fm.horizontalAdvance(label->text()));
    }

    int btnW = Utils::StyleHelper::navigationWidgetHeight();
    if (injected.openRunSettingsBar)
        btnW = qMax(btnW, injected.openRunSettingsBar->sizeHint().width());
    if (auto *button = qobject_cast<QToolButton *>(injected.openRunSettingsButton)) {
        btnW = qMax(btnW, button->sizeHint().width());
        btnW = qMax(btnW, button->iconSize().width() + kHeaderButtonIconPad);
    }

    return kHeaderLeftPadWide + labelW + kHeaderLabelButtonGap + btnW + kHeaderRightPad;
}

int columnWidth(const InjectedWidgets &injected)
{
    int width = kMinColumnWidth;
    width = qMax(width, headerComfortWidth(injected));
    if (injected.title)
        width = qMax(width, injected.title->sizeHint().width());

    if (auto *listWidget = qobject_cast<QListWidget *>(injected.list)) {
        const int padding
            = 2 * listWidget->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, listWidget)
            + listWidget->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, listWidget)
            + kListItemTextExtra;
        QFontMetrics fm(listWidget->font());
        for (int i = 0; i < listWidget->count(); ++i) {
            if (QListWidgetItem *item = listWidget->item(i))
                width = qMax(width, fm.horizontalAdvance(item->text()) + padding);
        }
    }

    int maxWidth = kMaxColumnWidthFallback;
    if (QWidget *main = Core::ICore::mainWindow())
        maxWidth = qMax(kMinColumnWidth, int(main->width() * kMaxColumnWidthMainWindowFraction));
    return qBound(kMinColumnWidth, width, maxWidth);
}

} // namespace ArgPresets::Internal::SelectorLayout
