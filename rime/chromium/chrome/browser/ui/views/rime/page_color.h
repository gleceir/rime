// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PAGE_COLOR_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PAGE_COLOR_H_

#include <optional>

#include "third_party/skia/include/core/SkColor.h"

class GURL;

namespace ui {
class ColorProvider;
struct ColorProviderKey;
}  // namespace ui

namespace views {
class Widget;
}  // namespace views

namespace rime {

// The toolbar can take the color of the page below it, as Aside's "Match tab
// bar color to the page" does. The color is kept per browser window and goes
// into the window's ColorProviderKey, where a mixer that runs after Chrome's
// recolors the toolbar and the address bar for it.
//
// The key carries it in `app_background_color`, which only web app windows
// otherwise use and which no mixer reads.

// The page color of `widget`'s window, if the toolbar is matching the page.
std::optional<SkColor> GetPageColor(const views::Widget* widget);

// Returns true if the color changed. The caller then has to theme the widget
// again.
bool SetPageColor(views::Widget* widget, std::optional<SkColor> color);

// Puts the page color into `key`, for BrowserWidget::GetColorProviderKey().
// Web app windows keep their own background color.
void ApplyPageColorToKey(const views::Widget* widget, ui::ColorProviderKey& key);

// Adds the mixer that recolors the toolbar. Safe to call more than once.
void EnsurePageColorMixerRegistered();

// The text and icon color the toolbar uses on `background`.
SkColor GetPageColorForeground(SkColor background);

// On the new tab page the panel holding the toolbar and the page has no color
// of its own: it shows the window material, a step darker than the window
// around it. The window keeps a page color then too, an opaque stand-in for
// the darkened material, so the toolbar's text and icons, and the colors
// Chrome derives from the toolbar, suit it.

// Whether `url` is the new tab page: chrome://newtab, or the
// chrome://new-tab-page it loads.
bool IsNewTabPageUrl(const GURL& url);

// Whether `widget`'s window shows the new tab page that way.
bool IsGlassPage(const views::Widget* widget);

// Returns true if it changed. The caller then has to paint the panel again.
bool SetGlassPage(views::Widget* widget, bool glass);

// What the panel paints over the window material, on a dark or light window.
SkColor GetGlassPageTint(bool dark);

// The opaque stand-in for the material under that tint.
SkColor GetGlassPageColor(bool dark);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PAGE_COLOR_H_
