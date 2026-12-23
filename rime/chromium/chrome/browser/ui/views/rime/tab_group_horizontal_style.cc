// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/tab_group_horizontal_style.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ref.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/ui/tabs/tab_style.h"
#include "chrome/browser/ui/views/rime/frame_chip_colors.h"
#include "chrome/browser/ui/views/rime/tab_group_preview_bubble.h"
#include "chrome/browser/ui/views/rime/tab_group_rime_style.h"
#include "chrome/browser/ui/views/tabs/hovercard/tab_hover_card_controller.h"
#include "chrome/browser/ui/views/tabs/tab_group_header.h"
#include "chrome/browser/ui/views/tabs/tab_group_style_views.h"
#include "chrome/browser/ui/views/tabs/tab_group_underline.h"
#include "chrome/browser/ui/views/tabs/tab_group_views.h"
#include "chrome/browser/ui/views/tabs/tab_slot_controller.h"
#include "chrome/browser/ui/views/tabs/tab_strip.h"
#include "components/tabs/public/tab_group.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets_f.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/view.h"
#include "ui/views/view_utils.h"

namespace rime {
namespace {

// The visible part of a horizontal tab, as in horizontal_tab_style_views.cc:
// a 33 DIP pill 4 DIPs below the top of the tab and 4 DIPs inside its sides.
constexpr int kPillTop = 4;
constexpr int kPillHeight = 33;
constexpr int kPillInset = 4;

// The chip's contents.
constexpr int kChipHorizontalPadding = 12;
constexpr int kDotSize = 8;
constexpr int kDotTitleSpacing = 7;
constexpr int kTitleCountSpacing = 6;
constexpr int kIconSpacing = 4;

// The card reaches this far around the pills of the group's header and tabs.
constexpr int kCardOutset = 3;

// The chip's wash, as alpha over the group's color: a step stronger under the
// pointer. Light frames need a little more to show.
constexpr SkAlpha kChipFillAlphaDark = 0x24;        // 14%
constexpr SkAlpha kChipFillAlphaLight = 0x2E;       // 18%
constexpr SkAlpha kChipHoverFillAlphaDark = 0x38;   // 22%
constexpr SkAlpha kChipHoverFillAlphaLight = 0x42;  // 26%
constexpr SkAlpha kChipEdgeAlpha = 0x40;            // 25%

// The card's wash and hairline.
constexpr SkAlpha kCardFillAlphaDark = 0x14;   // 8%
constexpr SkAlpha kCardFillAlphaLight = 0x1C;  // 11%
constexpr SkAlpha kCardEdgeAlpha = 0x2E;       // 18%

bool IsDarkFrame(const ui::ColorProvider& color_provider) {
  return color_utils::IsDark(color_provider.GetColor(ui::kColorFrameActive));
}

int GetPillCornerRadius() {
  return TabStyle::Get()->GetTopCornerRadius();
}

// The chip's tinted pill.
class ChipBackground : public views::Background {
 public:
  ChipBackground(SkColor group_color, SkAlpha fill_alpha)
      : group_color_(group_color), fill_alpha_(fill_alpha) {}

  // views::Background:
  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    PaintTabGroupTint(canvas, gfx::RectF(view->GetLocalBounds()),
                      GetPillCornerRadius(), group_color_, fill_alpha_,
                      kChipEdgeAlpha);
  }

 private:
  const SkColor group_color_;
  const SkAlpha fill_alpha_;
};

// The chip's focus ring follows Rime's pill while Rime's look is on, and
// Chrome's chip otherwise.
class ChipHighlightPathGenerator : public views::HighlightPathGenerator {
 public:
  ChipHighlightPathGenerator(const TabGroupHeader* header,
                             const views::View* title,
                             const TabGroupStyleViews& style)
      : header_(header), title_(title), style_(style) {}

  // views::HighlightPathGenerator:
  SkPath GetHighlightPath(const views::View* view) override {
    const int radius =
        header_->UseRimeStyle()
            ? HorizontalTabGroupHeaderRimeStyle::GetChipCornerRadius()
            : style_->GetHighlightPathGeneratorCornerRadius(title_);
    return SkPath::RRect(SkRRect::MakeRectXY(
        gfx::RectToSkRect(view->GetLocalBounds()), radius, radius));
  }

 private:
  const raw_ptr<const TabGroupHeader> header_;
  const raw_ptr<const views::View> title_;
  const raw_ref<const TabGroupStyleViews> style_;
};

// What the preview needs from a header in the horizontal tab row.
class HeaderPreviewSource : public TabGroupPreviewController::Source {
 public:
  HeaderPreviewSource(TabGroupHeader* header,
                      base::RepeatingCallback<bool()> can_show)
      : header_(header), can_show_(std::move(can_show)) {}

  // TabGroupPreviewController::Source:
  const TabGroup* GetTabGroup() const override {
    return header_->IsValid() ? &header_->GetTabGroup() : nullptr;
  }

  bool CanShowPreview() const override { return can_show_.Run(); }

  std::unique_ptr<TabHoverCardController::ScopedHideHoverCardLock>
  AcquireHoverCardHideLock() override {
    for (views::View* view = header_->parent(); view; view = view->parent()) {
      if (TabStrip* const tab_strip = views::AsViewClass<TabStrip>(view)) {
        TabHoverCardController* const controller =
            tab_strip->hover_card_controller();
        return controller ? controller->GetHoverCardHideLock() : nullptr;
      }
    }
    return nullptr;
  }

 private:
  const raw_ptr<TabGroupHeader> header_;
  const base::RepeatingCallback<bool()> can_show_;
};

}  // namespace

HorizontalTabGroupHeaderRimeStyle::HorizontalTabGroupHeaderRimeStyle(
    views::View* title_chip,
    views::Label* title,
    views::ImageView* sync_icon,
    views::ImageView* attention_indicator)
    : title_chip_(title_chip),
      title_(title),
      sync_icon_(sync_icon),
      attention_indicator_(attention_indicator),
      default_title_font_(title->font_list()) {
  dot_ = title_chip_->AddChildView(CreateTabGroupColorDot());
  dot_->SetVisible(false);

  count_ = title_chip_->AddChildView(std::make_unique<views::Label>());
  count_->SetAutoColorReadabilityEnabled(false);
  count_->SetBackgroundColor(SK_ColorTRANSPARENT);
  count_->SetSkipSubpixelRenderingOpacityCheck(true);
  count_->SetCanProcessEventsWithinSubtree(false);
  count_->GetViewAccessibility().SetIsIgnored(true);
  count_->SetVisible(false);
}

HorizontalTabGroupHeaderRimeStyle::~HorizontalTabGroupHeaderRimeStyle() =
    default;

// static
int HorizontalTabGroupHeaderRimeStyle::GetChipCornerRadius() {
  return GetPillCornerRadius();
}

int HorizontalTabGroupHeaderRimeStyle::GetHeaderWidth() const {
  return title_chip_->width() + 2 * kPillInset;
}

bool HorizontalTabGroupHeaderRimeStyle::Update(bool enabled,
                                               const State& state) {
  const ui::ColorProvider* const color_provider =
      title_chip_->GetColorProvider();
  if (!enabled || !color_provider) {
    if (enabled_) {
      enabled_ = false;
      dot_->SetVisible(false);
      count_->SetVisible(false);
      title_->SetFontList(default_title_font_);
      title_->SetSkipSubpixelRenderingOpacityCheck(false);
      background_.reset();
    }
    return false;
  }
  if (!enabled_) {
    // Drawn as a tab's title is: the same 13px font, and with grayscale
    // antialiasing on a transparent background. The label's default
    // background is opaque, which turns on subpixel text, and subpixel text
    // on the translucent chip comes out with colored fringes.
    title_->SetFontList(default_title_font_.DeriveWithSizeDelta(1));
    title_->SetBackgroundColor(SK_ColorTRANSPARENT);
    title_->SetSkipSubpixelRenderingOpacityCheck(true);
    count_->SetFontList(default_title_font_);
  }
  enabled_ = true;

  const bool hovered = state.hovered || state.highlighted;
  const bool dark = IsDarkFrame(*color_provider);
  const SkColor dim_color = GetFrameTabTitleColor(
      *color_provider, /*active=*/false, /*hovered=*/false);

  // Lay out the chip's contents from its leading edge.
  int x = kChipHorizontalPadding;
  const auto place = [&](views::View* view, int width, int height) {
    view->SetBounds(x, (kPillHeight - height) / 2, width, height);
    x += width;
  };

  SetTabGroupColorDotColor(dot_, state.group_color);
  dot_->SetVisible(true);
  place(dot_, kDotSize, kDotSize);

  if (sync_icon_->GetVisible()) {
    const int size = sync_icon_->GetPreferredSize(views::SizeBounds()).width();
    x += kIconSpacing;
    place(sync_icon_, size, size);
  } else {
    sync_icon_->SetBounds(0, 0, 0, 0);
  }

  title_->SetText(state.title);
  if (!state.title.empty()) {
    title_->SetEnabledColor(
        GetFrameTabTitleColor(*color_provider, /*active=*/false, hovered));
    const int title_width =
        std::min(title_->GetPreferredSize(views::SizeBounds()).width(),
                 std::max(state.max_title_width, 0));
    x += kDotTitleSpacing;
    place(title_, title_width, kPillHeight);
  } else {
    title_->SetBounds(0, 0, 0, 0);
  }

  if (attention_indicator_->GetVisible()) {
    const int size =
        attention_indicator_->GetPreferredSize(views::SizeBounds()).width();
    x += kIconSpacing;
    place(attention_indicator_, size, size);
  } else {
    attention_indicator_->SetBounds(0, 0, 0, 0);
  }

  // A collapsed group with a title shows its tab count after it.
  const bool show_count = state.collapsed && !state.title.empty();
  count_->SetVisible(show_count);
  if (show_count) {
    count_->SetText(base::NumberToString16(state.tab_count));
    count_->SetEnabledColor(dim_color);
    x += kTitleCountSpacing;
    place(count_, count_->GetPreferredSize(views::SizeBounds()).width(),
          kPillHeight);
  }

  x += kChipHorizontalPadding;
  // An untitled group's chip is a square around its dot.
  if (state.title.empty() && !sync_icon_->GetVisible() &&
      !attention_indicator_->GetVisible()) {
    x = kPillHeight;
    dot_->SetBounds((kPillHeight - kDotSize) / 2, (kPillHeight - kDotSize) / 2,
                    kDotSize, kDotSize);
  }
  title_chip_->SetBounds(kPillInset, kPillTop, x, kPillHeight);

  // Setting the background repaints it, so only do so when it changes.
  const SkAlpha fill_alpha =
      hovered ? (dark ? kChipHoverFillAlphaDark : kChipHoverFillAlphaLight)
              : (dark ? kChipFillAlphaDark : kChipFillAlphaLight);
  if (background_ != std::make_pair(state.group_color, fill_alpha)) {
    background_ = std::make_pair(state.group_color, fill_alpha);
    title_chip_->SetBackground(
        std::make_unique<ChipBackground>(state.group_color, fill_alpha));
  }
  return true;
}

gfx::Rect GetHorizontalTabGroupCardBounds(const views::View* card,
                                          const views::View* leading_view,
                                          const views::View* trailing_view) {
  gfx::RectF leading_bounds =
      views::View::ConvertRectToTarget(leading_view->parent(), card->parent(),
                                       gfx::RectF(leading_view->bounds()));
  gfx::RectF trailing_bounds =
      views::View::ConvertRectToTarget(trailing_view->parent(), card->parent(),
                                       gfx::RectF(trailing_view->bounds()));
  leading_bounds.Inset(gfx::InsetsF::VH(0, kPillInset));
  trailing_bounds.Inset(gfx::InsetsF::VH(0, kPillInset));

  gfx::Rect bounds = gfx::ToEnclosingRect(leading_bounds);
  bounds.UnionEvenIfEmpty(gfx::ToEnclosingRect(trailing_bounds));
  bounds.set_y(bounds.y() + kPillTop);
  bounds.set_height(kPillHeight);
  bounds.Outset(kCardOutset);
  return bounds;
}

void PaintHorizontalTabGroupCard(gfx::Canvas* canvas,
                                 const views::View* card,
                                 SkColor group_color) {
  const ui::ColorProvider* const color_provider = card->GetColorProvider();
  if (!color_provider) {
    return;
  }
  PaintTabGroupTint(
      canvas, gfx::RectF(card->GetLocalBounds()),
      GetPillCornerRadius() + kCardOutset, group_color,
      IsDarkFrame(*color_provider) ? kCardFillAlphaDark : kCardFillAlphaLight,
      kCardEdgeAlpha);
}

}  // namespace rime

// Rime's hooks in TabGroupHeader and TabGroupUnderline, kept here so the
// patches to those files stay small.

bool TabGroupHeader::UseRimeStyle() const {
  return rime_style_ && IsValid() && !is_ephemeral_ &&
         !tab_slot_controller_->GetFocusedGroup().has_value();
}

void TabGroupHeader::InitRimeStyle() {
  rime_style_ = std::make_unique<rime::HorizontalTabGroupHeaderRimeStyle>(
      title_chip_, title_, sync_icon_, attention_indicator_);
  views::HighlightPathGenerator::Install(
      title_chip_, std::make_unique<rime::ChipHighlightPathGenerator>(
                       this, title_, *group_style_));
  rime_preview_ = std::make_unique<rime::TabGroupPreviewController>(
      this,
      std::make_unique<rime::HeaderPreviewSource>(
          this, base::BindRepeating(
                    [](const TabGroupHeader* header) {
                      return header->UseRimeStyle() && !header->dragging() &&
                             !header->editor_bubble_tracker_.is_open();
                    },
                    base::Unretained(this))),
      views::BubbleBorder::TOP_LEFT);
}

bool TabGroupHeader::UpdateRimeChip(bool group_changed) {
  if (!rime_style_) {
    return false;
  }
  const bool enabled = UseRimeStyle();
  rime::HorizontalTabGroupHeaderRimeStyle::State state;
  if (enabled) {
    state.collapsed = is_collapsed_;
    state.hovered = is_title_chip_hovered_;
    state.highlighted = editor_bubble_tracker_.is_open();
    state.tab_count = GetTabGroup().tab_count();
    state.title = group_title_;
    state.group_color = color_;
    // As for Chrome's chip: half a standard tab, less the sync icon.
    state.max_title_width =
        (tab_style_->GetStandardWidth(/*is_split=*/false) -
         tab_style_->GetTabOverlap()) /
            2 -
        (sync_icon_->GetVisible() ? group_style_->GetSyncIconWidth() : 0);
  }
  const bool rime = rime_style_->Update(enabled, state);
  if (group_changed && rime_preview_) {
    rime_preview_->OnGroupChanged();
  }
  return rime;
}

void TabGroupHeader::OnRimeHoverChanged() {
  if (rime_preview_) {
    rime_preview_->OnHeaderHoverChanged(is_title_chip_hovered_);
  }
  if (UseRimeStyle()) {
    UpdateRimeChip(/*group_changed=*/false);
  }
}

void TabGroupHeader::HideRimePreview() {
  if (rime_preview_) {
    rime_preview_->Hide();
  }
}

int TabGroupHeader::GetRimeDesiredWidth() const {
  return rime_style_->GetHeaderWidth();
}

HoverCardAnchorTarget* TabGroupHeader::GetRimeHoverCardTarget() {
  // Rime shows no group hover card; a collapsed group lists its tabs instead.
  return UseRimeStyle() ? nullptr : this;
}

bool TabGroupUnderline::IsRimeCard() const {
  return tab_group_views_->header() &&
         tab_group_views_->header()->UseRimeStyle();
}
