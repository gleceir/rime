// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_TAB_ROW_ICONS_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_TAB_ROW_ICONS_H_

namespace gfx {
struct VectorIcon;
}

namespace rime {

// The glyphs of the horizontal tab row's buttons, drawn to match Aside's
// pixel for pixel at their canvas size.

// The New Tab plus on a 16 DIP canvas: two 2 DIP bars, each drawn on its own
// so that they overlap at the center when drawn translucent, as Aside's do.
extern const gfx::VectorIcon kTabRowAddIcon;

// A tab's close cross on a 24 DIP canvas, the size of the close button: two
// 1 DIP diagonals, 6 DIPs across.
extern const gfx::VectorIcon kTabCloseIcon;

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_TAB_ROW_ICONS_H_
