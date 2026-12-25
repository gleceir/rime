// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_OFFSCREEN_TABS_PILL_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_OFFSCREEN_TABS_PILL_H_

#include <memory>

class BrowserWindowInterface;
class TabStripView;

namespace views {
class View;
}

namespace rime {

// Dia's "+N tabs" pill: while the selected tab is scrolled out of the
// sidebar's tab list, a small acrylic pill floats at the edge of the list it
// went past, with the selected tab's icon, how many other tabs are hidden on
// that side, and an arrow toward them. Clicking it scrolls the selected tab
// back into view. It fades in and out, and is off with
// rime.offscreen_tabs_pill.
//
// The pill is a child of `tab_strip`, laid out by itself over the unpinned
// tabs' scroll view.
std::unique_ptr<views::View> CreateOffscreenTabsPill(
    TabStripView* tab_strip,
    BrowserWindowInterface* browser);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_OFFSCREEN_TABS_PILL_H_
