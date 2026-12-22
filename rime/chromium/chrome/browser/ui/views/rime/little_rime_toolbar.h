// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_LITTLE_RIME_TOOLBAR_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_LITTLE_RIME_TOOLBAR_H_

class BrowserWindowInterface;
class LocationBarView;

namespace views {
class View;
}

namespace rime {

// Sets up the toolbar of a Little Rime window, which is the window's title
// row, as in Little Zen: an Open in Rime button and Back before the
// location bar, whose address can be typed in as in a normal window.
void InitLittleRimeToolbar(BrowserWindowInterface* browser,
                           views::View* toolbar,
                           LocationBarView* location_bar);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_LITTLE_RIME_TOOLBAR_H_
