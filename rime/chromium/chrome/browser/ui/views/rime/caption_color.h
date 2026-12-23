// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_CAPTION_COLOR_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_CAPTION_COLOR_H_

#include <optional>

#include "third_party/skia/include/core/SkColor.h"

namespace views {
class Widget;
}  // namespace views

namespace rime {

// The color of the window's caption buttons where they sit over something
// other than the toolbar, as over the header of a split page that isn't
// active, which has its page's color. None while they sit over the toolbar.
std::optional<SkColor> GetCaptionButtonColorOverride(
    const views::Widget* widget);
void SetCaptionButtonColorOverride(views::Widget* widget,
                                   std::optional<SkColor> color);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_CAPTION_COLOR_H_
