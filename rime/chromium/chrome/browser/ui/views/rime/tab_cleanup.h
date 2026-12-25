// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_TAB_CLEANUP_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_TAB_CLEANUP_H_

#include <cstddef>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "components/prefs/pref_change_registrar.h"

class BrowserWindowInterface;
class TabStripModel;

namespace rime {

// How many tabs the sidebar's "Clear" link would close: the unpinned tabs
// that aren't in a group.
size_t CountClearableTabs(const TabStripModel& model);

// Closes the unpinned tabs that aren't in a group, as Dia's "Clear" does, and
// shows a toast whose Undo reopens them from recently closed. If that would
// leave the window without tabs, a new tab is opened first.
void ClearUnpinnedTabs(BrowserWindowInterface* browser);

// The opt-in cleanup (rime.tab_cleanup_enabled): every half hour, and a
// minute after the window opens, tabs left idle longer than
// rime.tab_cleanup_after are moved into a group titled "Cleaned up · <date>"
// that is then closed. Closed groups stay saved, so the tabs can be reopened
// from the sidebar's saved groups shelf, and a toast offers Undo.
//
// Never taken: the active tab and the other half of its split, pinned tabs,
// tabs in a group or a split, tabs playing sound or being captured, and tabs
// that would ask before leaving (a beforeunload or unload handler, which is
// how pages with typed but unsaved text usually show it). Duplicates of
// another open tab and new tab pages are taken after an hour, or sooner if
// the threshold is shorter.
//
// One per normal browser window, owned by its BrowserView.
class TabCleanup {
 public:
  explicit TabCleanup(BrowserWindowInterface* browser);
  TabCleanup(const TabCleanup&) = delete;
  TabCleanup& operator=(const TabCleanup&) = delete;
  ~TabCleanup();

  // Cleans up now, whatever the pref says. Returns how many tabs were moved.
  size_t CleanUpNow();

 private:
  void OnPrefChanged();
  void OnTimer();
  void OnBrowserDidClose(BrowserWindowInterface* browser);

  raw_ptr<BrowserWindowInterface> browser_;
  PrefChangeRegistrar pref_change_registrar_;
  base::OneShotTimer startup_timer_;
  base::RepeatingTimer timer_;
  base::CallbackListSubscription browser_did_close_subscription_;
  base::WeakPtrFactory<TabCleanup> weak_ptr_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_TAB_CLEANUP_H_
