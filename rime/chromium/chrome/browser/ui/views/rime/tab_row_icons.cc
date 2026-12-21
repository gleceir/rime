// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/tab_row_icons.h"

#include "components/vector_icons/cc_macros.h"
#include "ui/gfx/vector_icon_types.h"

#define DECLARE_VECTOR_COMMAND(x) using gfx::x;
DECLARE_VECTOR_COMMANDS

namespace rime {

// Each bar ends a third of a pixel short of the 10 DIP square, which gives
// the soft ends Aside's plus has.
VECTOR_ICON_REP_TEMPLATE(kTabRowAddPath, CANVAS_DIMENSIONS, 16,
MOVE_TO, 3.34f, 7,
H_LINE_TO, 12.66f,
V_LINE_TO, 9,
H_LINE_TO, 3.34f,
CLOSE,
NEW_PATH,
MOVE_TO, 7, 3.34f,
H_LINE_TO, 9,
V_LINE_TO, 12.66f,
H_LINE_TO, 7,
CLOSE)
VECTOR_ICON_TEMPLATE_CC(kTabRowAddRepList, kTabRowAddIcon, {kTabRowAddPath})

// The square caps fill the end pixels, as in Aside's cross.
VECTOR_ICON_REP_TEMPLATE(kTabClosePath, CANVAS_DIMENSIONS, 24,
STROKE, 1,
CAP_SQUARE,
MOVE_TO, 9.5f, 9.5f,
LINE_TO, 14.5f, 14.5f,
MOVE_TO, 14.5f, 9.5f,
LINE_TO, 9.5f, 14.5f)
VECTOR_ICON_TEMPLATE_CC(kTabCloseRepList, kTabCloseIcon, {kTabClosePath})

}  // namespace rime
