// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SIDEBAR_TIDY_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SIDEBAR_TIDY_H_

class BrowserWindowInterface;
class TabStripView;

namespace views {
class View;
}

namespace rime {

// Adds the sidebar's tidying controls over `tab_strip`, the vertical tab
// strip in `sidebar`:
//  - the "+N tabs" pill (offscreen_tabs_pill.h), and
//  - a dim "Clear" link at the trailing end of the New Tab row, shown while
//    the pointer is over `sidebar`, that closes the unpinned tabs outside
//    groups (tab_cleanup.h's ClearUnpinnedTabs()).
// Both are children of `tab_strip` that lay themselves out. Does nothing if
// they are already there.
void AttachSidebarTidy(TabStripView* tab_strip,
                       BrowserWindowInterface* browser,
                       views::View* sidebar);

// Removes them again, before `tab_strip` leaves the sidebar.
void DetachSidebarTidy(TabStripView* tab_strip);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SIDEBAR_TIDY_H_
