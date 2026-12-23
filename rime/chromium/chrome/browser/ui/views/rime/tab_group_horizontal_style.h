// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_HORIZONTAL_STYLE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_HORIZONTAL_STYLE_H_

#include <optional>
#include <string>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/rect.h"

namespace gfx {
class Canvas;
}  // namespace gfx

namespace views {
class ImageView;
class Label;
class View;
}  // namespace views

namespace rime {

// Tab groups in the horizontal tab row look like the sidebar's: a group's
// header is a pill like a tab's, faintly tinted in the group's color, with a
// dot of it and the title, and an expanded group's header and tabs sit on one
// faint card of the group's color in place of Chrome's underline.

// The header's chip: a pill as tall as a tab's, with a dot in the group's
// color, then the title and, for a collapsed group, its tab count. An
// untitled group's chip holds only the dot.
class HorizontalTabGroupHeaderRimeStyle {
 public:
  struct State {
    bool collapsed = false;
    bool hovered = false;
    // Whether the group's editor bubble is open.
    bool highlighted = false;
    int tab_count = 0;
    std::u16string title;
    SkColor group_color = SK_ColorTRANSPARENT;
    // The widest the title may be, as for Chrome's chip.
    int max_title_width = 0;
  };

  // Adds the dot and count to `title_chip`, hidden until Update() turns
  // Rime's look on.
  HorizontalTabGroupHeaderRimeStyle(views::View* title_chip,
                                    views::Label* title,
                                    views::ImageView* sync_icon,
                                    views::ImageView* attention_indicator);
  HorizontalTabGroupHeaderRimeStyle(const HorizontalTabGroupHeaderRimeStyle&) =
      delete;
  HorizontalTabGroupHeaderRimeStyle& operator=(
      const HorizontalTabGroupHeaderRimeStyle&) = delete;
  ~HorizontalTabGroupHeaderRimeStyle();

  // Lays out and colors the chip in Rime's look when `enabled`, or takes the
  // look off. Returns `enabled`.
  bool Update(bool enabled, const State& state);

  // The header's width around the chip.
  int GetHeaderWidth() const;

  // The corner radius of the chip and its focus ring.
  static int GetChipCornerRadius();

 private:
  const raw_ptr<views::View> title_chip_;
  const raw_ptr<views::Label> title_;
  const raw_ptr<views::ImageView> sync_icon_;
  const raw_ptr<views::ImageView> attention_indicator_;
  raw_ptr<views::View> dot_ = nullptr;
  raw_ptr<views::Label> count_ = nullptr;
  const gfx::FontList default_title_font_;
  std::optional<std::pair<SkColor, SkAlpha>> background_;
  bool enabled_ = false;
};

// The card behind an expanded group's header and tabs, from `leading_view` to
// `trailing_view`, in the coordinates of `card`'s parent.
gfx::Rect GetHorizontalTabGroupCardBounds(const views::View* card,
                                          const views::View* leading_view,
                                          const views::View* trailing_view);

// Paints the card over all of `card`.
void PaintHorizontalTabGroupCard(gfx::Canvas* canvas,
                                 const views::View* card,
                                 SkColor group_color);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_HORIZONTAL_STYLE_H_
