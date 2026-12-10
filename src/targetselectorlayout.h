#pragma once

// Best-effort layout for injecting an Argument Presets column into
// ProjectExplorer::Internal::MiniProjectTargetSelector.
//
// Written against Qt Creator 20 internals (constants not re-verified for 21:
// miniprojecttargetselector.h only exposes the class, not these values):
//   GenericListWidget row height = 30
//   createTitleLabel panelHeight = fontMetrics().height() + 12
//
// Anchors (preferred order):
//   1. Visible kit/build/deploy/run GenericListWidget with real geometry
//   2. Any other visible direct-child list (e.g. ProjectListView)
//   3. Summary-only: right edge of visible summary / kit-area content
//
// Hide the column only when nothing usable is laid out yet (redesign, or
// Show before QtC finished doLayout). Do not invent floating/overlap geometry.

class QListWidget;
class QWidget;

namespace ArgPresets::Internal::SelectorLayout {

// MiniProjectTargetSelector::GenericListWidget (Qt Creator 20).
inline constexpr int kRowHeight = 30;
inline constexpr int kMinColumnWidth = 100;
inline constexpr int kMaxColumnWidthFallback = 280;
inline constexpr double kMaxColumnWidthMainWindowFraction = 0.4;

// MiniProjectTargetSelector::createTitleLabel (Qt Creator 20).
inline constexpr int kTitleBarFontPadding = 12;

inline constexpr int kListTextPad = 6;
inline constexpr int kSelectorGap = 1;
inline constexpr int kPopupChrome = 1;
inline constexpr int kAnchorXSlop = 1;
inline constexpr int kHeaderLeftPad = 6;
inline constexpr int kHeaderLeftPadWide = 8;
inline constexpr int kHeaderRightPad = 6;
inline constexpr int kHeaderLabelButtonGap = 10;
inline constexpr int kHeaderButtonIconPad = 10;
inline constexpr int kHeaderButtonRightMargin = 1;
inline constexpr int kHeaderOverlapSlop = 4;
inline constexpr int kListItemTextExtra = 10;
// List geometry bottom = selector client bottom. QtC doLayout uses
// bottomMargin 9 with a +1 in listHeight (lists end at height-8, above the
// 8px chrome paint). Keeping that inset here left a dead empty strip under
// our column; sit flush on the popup bottom instead.
inline constexpr int kPopupBottomInset = 0;

inline constexpr int kAttachRetryLimit = 20;
inline constexpr int kAttachRetryMs = 50;

struct InjectedWidgets
{
    QWidget *title = nullptr;
    QWidget *list = nullptr;
    QWidget *openRunSettingsBar = nullptr;
    QWidget *titleLabel = nullptr;
    QWidget *openRunSettingsButton = nullptr;
};

struct ColumnGeometry
{
    int x = 0;
    int listY = 0;
    int listH = 0;
    int titleY = 0;
    int titleH = 0;
    // True when no kit/project lists are visible (single kit / summary popup).
    bool summaryOnly = false;
};

bool isInjectedWidget(const QWidget *widget, const InjectedWidgets &injected);

// Rightmost visible kit/build/deploy/run list (GenericListWidget) with
// real geometry. Null when QtC hid those lists or they have not been laid out.
QWidget *findKitRunListAnchor(QWidget *selector, const InjectedWidgets &injected);

// Rightmost visible direct-child item view (includes ProjectListView).
QWidget *findAnyListAnchor(QWidget *selector, const InjectedWidgets &injected);

bool computeColumnGeometry(QWidget *selector,
                           const InjectedWidgets &injected,
                           ColumnGeometry *out);

int siblingTitleBarHeight(QWidget *selector, const InjectedWidgets &injected);
int defaultTitleHeight(QWidget *selector, const InjectedWidgets &injected);
int headerComfortWidth(const InjectedWidgets &injected);
int columnWidth(const InjectedWidgets &injected);

} // namespace ArgPresets::Internal::SelectorLayout
