// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_RIME_PREFS_H_
#define CHROME_BROWSER_UI_RIME_RIME_PREFS_H_

namespace rime::prefs {

// Whether links from other apps open in a Little Rime window instead of a tab.
// On by default.
inline constexpr char kLittleRimeEnabled[] = "rime.little_rime_enabled";

// Whether links can open in Peek, a preview over the current page: links
// clicked with kPeekTrigger's modifier, and links to other sites clicked in a
// pinned tab. On by default.
inline constexpr char kPeekEnabled[] = "rime.peek_enabled";

// Which modifier opens a clicked link in Peek, a PeekTrigger. As in Zen's
// Glance, Alt by default.
inline constexpr char kPeekTrigger[] = "rime.peek_trigger";

// Whether the expanded sidebar lists closed tab groups, which stay saved, at
// its foot so they can be reopened. On by default.
inline constexpr char kSavedGroupsShelfEnabled[] =
    "rime.saved_groups_shelf_enabled";

// Whether the user folded that list away under its header. Off by default.
inline constexpr char kSavedGroupsShelfCollapsed[] =
    "rime.saved_groups_shelf_collapsed";

// Whether a pinned tab that has navigated away from its pinned URL shows a
// "Back to pinned" arrow over its icon on hover. On by default.
inline constexpr char kPinnedReturnButton[] = "rime.pinned_return_button";

// Whether Rime shows small confirmation toasts (link copied, zoom, tab moved).
// Toasts that carry an Undo always show. On by default.
inline constexpr char kToastsEnabled[] = "rime.toasts_enabled";

// Whether holding Ctrl while pressing Tab shows a grid of tabs to switch to.
// On by default.
inline constexpr char kTabSwitcherEnabled[] = "rime.tab_switcher_enabled";

// Whether tab hover cards carry action buttons (pin, bookmark, split with the
// current tab). On by default.
inline constexpr char kHoverCardActions[] = "rime.hover_card_actions";

// Whether the sidebar shows a "+N tabs" pill when the selected tab is
// scrolled out of view. On by default.
inline constexpr char kOffscreenTabsPill[] = "rime.offscreen_tabs_pill";

// Whether the sidebar shows a "Clear" link that closes the unpinned tabs.
// On by default.
inline constexpr char kClearTabsButton[] = "rime.clear_tabs_button";

// Whether idle tabs are moved into a saved "Cleaned up" group. Off by default.
inline constexpr char kTabCleanupEnabled[] = "rime.tab_cleanup_enabled";

// How long a tab must be idle before cleanup takes it, a TabCleanupAfter.
inline constexpr char kTabCleanupAfter[] = "rime.tab_cleanup_after";

// Whether closing a split asks for a second click. On by default.
inline constexpr char kSplitConfirmClose[] = "rime.split_confirm_close";

// Whether holding a dragged tab over another tab in the sidebar makes the two
// a split. On by default.
inline constexpr char kSplitDragMerge[] = "rime.split_drag_merge";

// Whether a starting download flies into the toolbar's downloads button.
// On by default.
inline constexpr char kDownloadAnimation[] = "rime.download_animation";

// Whether tab titles drop unread counters such as "(3) " and the site's own
// name, as in " - YouTube" (rime/tab_title_tidy.h). On by default.
inline constexpr char kTidyTabTitles[] = "rime.tidy_tab_titles";

// Whether a built-in list of app-like sites (mail, calendars, chat, music) is
// never frozen or discarded, so their notifications and sound keep going.
// On by default.
inline constexpr char kKeepAppSitesAwake[] = "rime.keep_app_sites_awake";

// Values of kTabCleanupAfter. Stored in prefs: don't renumber.
enum class TabCleanupAfter {
  k12Hours = 0,
  k1Day = 1,
  k1Week = 2,
  kMaxValue = k1Week,
};

// Values of kPeekTrigger. Stored in prefs: don't renumber.
enum class PeekTrigger {
  kAlt = 0,
  kCtrl = 1,
  kShift = 2,
  kMaxValue = kShift,
};

}  // namespace rime::prefs

#endif  // CHROME_BROWSER_UI_RIME_RIME_PREFS_H_
