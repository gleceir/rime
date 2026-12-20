// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/aside_icons.h"

#include "components/vector_icons/cc_macros.h"
#include "ui/gfx/vector_icon_types.h"

#define DECLARE_VECTOR_COMMAND(x) using gfx::x;
DECLARE_VECTOR_COMMANDS

namespace rime {

VECTOR_ICON_REP_TEMPLATE(kBackPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
MOVE_TO, 12.5f, 4.5f,
LINE_TO, 7, 10,
LINE_TO, 12.5f, 15.5f)
VECTOR_ICON_TEMPLATE_CC(kBackRepList, kBackIcon, {kBackPath})

VECTOR_ICON_REP_TEMPLATE(kForwardPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
MOVE_TO, 7.5f, 4.5f,
LINE_TO, 13, 10,
LINE_TO, 7.5f, 15.5f)
VECTOR_ICON_TEMPLATE_CC(kForwardRepList, kForwardIcon, {kForwardPath})

// Three quarters of a circle, running clockwise into an arrowhead at the top.
VECTOR_ICON_REP_TEMPLATE(kReloadPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
MOVE_TO, 15.2f, 7,
ARC_TO, 6, 6, 0, 1, 1, 10, 4,
MOVE_TO, 7.75f, 1.75f,
LINE_TO, 10, 4,
LINE_TO, 7.75f, 6.25f)
VECTOR_ICON_TEMPLATE_CC(kReloadRepList, kReloadIcon, {kReloadPath})

VECTOR_ICON_REP_TEMPLATE(kStopPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
MOVE_TO, 5.5f, 5.5f,
LINE_TO, 14.5f, 14.5f,
MOVE_TO, 14.5f, 5.5f,
LINE_TO, 5.5f, 14.5f)
VECTOR_ICON_TEMPLATE_CC(kStopRepList, kStopIcon, {kStopPath})

VECTOR_ICON_REP_TEMPLATE(kSearchPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
CIRCLE, 8.5f, 8.5f, 5.25f,
MOVE_TO, 12.5f, 12.5f,
LINE_TO, 16.5f, 16.5f)
VECTOR_ICON_TEMPLATE_CC(kSearchRepList, kSearchIcon, {kSearchPath})

VECTOR_ICON_REP_TEMPLATE(kSidebarLeftPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
ROUND_RECT, 2.75f, 4.25f, 14.5f, 11.5f, 2.5f,
MOVE_TO, 7.75f, 4.25f,
LINE_TO, 7.75f, 15.75f)
VECTOR_ICON_TEMPLATE_CC(kSidebarLeftRepList, kSidebarLeftIcon,
                        {kSidebarLeftPath})

VECTOR_ICON_REP_TEMPLATE(kSidebarRightPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
ROUND_RECT, 2.75f, 4.25f, 14.5f, 11.5f, 2.5f,
MOVE_TO, 12.25f, 4.25f,
LINE_TO, 12.25f, 15.75f)
VECTOR_ICON_TEMPLATE_CC(kSidebarRightRepList, kSidebarRightIcon,
                        {kSidebarRightPath})

// Three short lines, for the app menu.
VECTOR_ICON_REP_TEMPLATE(kMenuPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
MOVE_TO, 4, 5.75f,
LINE_TO, 16, 5.75f,
MOVE_TO, 4, 10,
LINE_TO, 16, 10,
MOVE_TO, 4, 14.25f,
LINE_TO, 16, 14.25f)
VECTOR_ICON_TEMPLATE_CC(kMenuRepList, kMenuIcon, {kMenuPath})

// A plus, for the new tab button.
VECTOR_ICON_REP_TEMPLATE(kAddPath, CANVAS_DIMENSIONS, 20,
STROKE, 1.5f,
MOVE_TO, 10, 4.5f,
LINE_TO, 10, 15.5f,
MOVE_TO, 4.5f, 10,
LINE_TO, 15.5f, 10)
VECTOR_ICON_TEMPLATE_CC(kAddRepList, kAddIcon, {kAddPath})

}  // namespace rime
