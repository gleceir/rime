// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_RIME_STYLE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_RIME_STYLE_H_

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"

namespace gfx {
class Canvas;
class RectF;
}  // namespace gfx

namespace views {
class Background;
class ImageView;
class Label;
class LabelButton;
class View;
}  // namespace views

namespace rime {

// In the expanded sidebar, an expanded group's header and tabs sit together on
// one card washed in the group's color. The card has this much room around
// its header and tabs...
inline constexpr int kTabGroupCardPadding = 4;
// ...and is set this far in from the top and bottom of the group.
inline constexpr int kTabGroupCardMargin = 1;

// Paints a rounded rect washed in `group_color` at `fill_alpha`, with a one
// pixel hairline of it at `edge_alpha` just inside the edge. `bounds` and
// `radius` are in DIPs. Shared by the sidebar's cards and the horizontal tab
// row's headers and cards.
void PaintTabGroupTint(gfx::Canvas* canvas,
                       const gfx::RectF& bounds,
                       float radius,
                       SkColor group_color,
                       SkAlpha fill_alpha,
                       SkAlpha edge_alpha);

// A dot in a group's color, as in group headers.
std::unique_ptr<views::View> CreateTabGroupColorDot();
void SetTabGroupColorDotColor(views::View* dot, SkColor color);

// The background of a vertical TabGroupView: paints the card when
// TabGroupView::ShouldPaintRimeCard() says so.
std::unique_ptr<views::Background> CreateTabGroupCardBackground();

// The look of a group header in the expanded sidebar: a flat row as tall as a
// tab, with a chevron, a dot in the group's color and the title, which gets
// the hovered tab's chip under the pointer. A collapsed group shows its tab
// count at the trailing end.
class TabGroupHeaderRimeStyle {
 public:
  struct State {
    bool collapsed = false;
    bool hovered = false;
    // Whether the group's editor bubble is open.
    bool highlighted = false;
    int tab_count = 0;
    std::u16string title;
    SkColor group_color = SK_ColorTRANSPARENT;
  };

  // Adds the chevron, dot and count to `header`, hidden until Update() turns
  // Rime's look on.
  TabGroupHeaderRimeStyle(views::View* header,
                          views::Label* title,
                          views::LabelButton* editor_button,
                          views::ImageView* collapse_icon);
  TabGroupHeaderRimeStyle(const TabGroupHeaderRimeStyle&) = delete;
  TabGroupHeaderRimeStyle& operator=(const TabGroupHeaderRimeStyle&) = delete;
  ~TabGroupHeaderRimeStyle();

  // The header's insets while Rime's look is on.
  static gfx::Insets GetInsets();

  // Puts Rime's look on the header when `enabled`, or takes it off. Returns
  // true when this took it off, so the header should restyle itself.
  bool Update(bool enabled, const State& state);

  bool enabled() const { return enabled_; }

 private:
  const raw_ptr<views::View> header_;
  const raw_ptr<views::Label> title_;
  const raw_ptr<views::LabelButton> editor_button_;
  const raw_ptr<views::ImageView> collapse_icon_;
  raw_ptr<views::ImageView> chevron_ = nullptr;
  raw_ptr<views::View> dot_ = nullptr;
  raw_ptr<views::Label> count_ = nullptr;
  const gfx::FontList default_title_font_;
  std::optional<SkColor> background_color_;
  std::optional<std::pair<bool, SkColor>> chevron_state_;
  bool enabled_ = false;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_RIME_STYLE_H_
