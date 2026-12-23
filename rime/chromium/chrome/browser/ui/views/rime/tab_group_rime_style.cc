// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/tab_group_rime_style.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/tabs/tab_group_theme.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/rime/frame_chip_colors.h"
#include "chrome/browser/ui/views/rime/tab_group_preview_bubble.h"
#include "chrome/browser/ui/views/tabs/common/tab_group_header_view.h"
#include "chrome/browser/ui/views/tabs/common/tab_group_view.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_types.h"
#include "components/tabs/public/tab_group.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace rime {
namespace {

constexpr int kChevronSize = 16;
constexpr int kDotSize = 8;
// Header insets, matching a sidebar tab's: the chevron is where a favicon is,
// and the editor button's icon is where a tab's close button is.
constexpr int kHeaderLeadingInset = 7;
constexpr int kHeaderTrailingInset = 3;
constexpr int kEditorButtonPadding = 4;
// The editor button's hover square, as a tab's close button's in
// aside_metrics.h.
constexpr int kEditorButtonCornerRadius = 5;
constexpr float kEditorButtonHoverOpacity = 0.08f;

// The card's wash and hairline, as alpha over the group's color.
constexpr SkAlpha kCardFillAlphaDark = 0x1A;   // 10%
constexpr SkAlpha kCardFillAlphaLight = 0x24;  // 14%
constexpr SkAlpha kCardEdgeAlpha = 0x38;       // 22%

bool IsDarkFrame(const ui::ColorProvider& color_provider) {
  return color_utils::IsDark(color_provider.GetColor(ui::kColorFrameActive));
}

// Chrome's editor button highlight: a circle around its icon.
constexpr float kChromeEditorButtonHighlightOpacity = 0.2f;

void InstallChromeEditorButtonHighlight(views::LabelButton* button) {
  auto highlight_path =
      std::make_unique<views::CircleHighlightPathGenerator>(gfx::Insets());
  highlight_path->set_use_contents_bounds(true);
  views::HighlightPathGenerator::Install(button, std::move(highlight_path));
  views::InkDrop::Get(button)->SetHighlightOpacity(
      kChromeEditorButtonHighlightOpacity);
}

int GetTabCornerRadius() {
  return GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius);
}

// A dot in the group's color.
class GroupColorDot : public views::View {
  METADATA_HEADER(GroupColorDot, views::View)

 public:
  GroupColorDot() { SetCanProcessEventsWithinSubtree(false); }

  void SetColor(SkColor color) {
    if (color_ == color) {
      return;
    }
    color_ = color;
    SchedulePaint();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kDotSize, kDotSize);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(color_);
    canvas->DrawCircle(gfx::RectF(GetContentsBounds()).CenterPoint(),
                       kDotSize / 2.0f, flags);
  }

 private:
  SkColor color_ = SK_ColorTRANSPARENT;
};

BEGIN_METADATA(GroupColorDot)
END_METADATA

class TabGroupCardBackground : public views::Background {
 public:
  TabGroupCardBackground() = default;

  // views::Background:
  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    const TabGroupView* const group = views::AsViewClass<TabGroupView>(view);
    if (!group || !group->ShouldPaintRimeCard() || !view->GetColorProvider() ||
        !view->GetWidget()) {
      return;
    }
    const ui::ColorProvider& color_provider = *view->GetColorProvider();
    const SkColor group_color = color_provider.GetColor(
        GetTabGroupTabStripColorId(group->tab_group_visual_data().color(),
                                   view->GetWidget()->ShouldPaintAsActive()));

    gfx::RectF bounds(view->GetLocalBounds());
    bounds.Inset(gfx::InsetsF::VH(kTabGroupCardMargin, 0));
    if (bounds.IsEmpty()) {
      return;
    }

    PaintTabGroupTint(
        canvas, bounds, GetTabCornerRadius() + kTabGroupCardPadding,
        group_color,
        IsDarkFrame(color_provider) ? kCardFillAlphaDark : kCardFillAlphaLight,
        kCardEdgeAlpha);
  }
};

}  // namespace

void PaintTabGroupTint(gfx::Canvas* canvas,
                       const gfx::RectF& dip_bounds,
                       float radius,
                       SkColor group_color,
                       SkAlpha fill_alpha,
                       SkAlpha edge_alpha) {
  if (dip_bounds.IsEmpty()) {
    return;
  }
  gfx::ScopedCanvas scoped_canvas(canvas);
  const float scale = canvas->UndoDeviceScaleFactor();
  gfx::RectF bounds = dip_bounds;
  bounds.Scale(scale);
  radius *= scale;
  const SkPath path = SkPath::RRect(
      SkRRect::MakeRectXY(gfx::RectFToSkRect(bounds), radius, radius));

  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(SkColorSetA(group_color, fill_alpha));
  canvas->DrawPath(path, flags);

  // A hairline just inside the edge, like the active tab's. The outer half
  // of the stroke is clipped.
  canvas->ClipPath(path, /*do_anti_alias=*/true);
  flags.setStyle(cc::PaintFlags::kStroke_Style);
  flags.setStrokeWidth(2 * scale);
  flags.setColor(SkColorSetA(group_color, edge_alpha));
  canvas->DrawPath(path, flags);
}

std::unique_ptr<views::View> CreateTabGroupColorDot() {
  return std::make_unique<GroupColorDot>();
}

void SetTabGroupColorDotColor(views::View* dot, SkColor color) {
  views::AsViewClass<GroupColorDot>(dot)->SetColor(color);
}

std::unique_ptr<views::Background> CreateTabGroupCardBackground() {
  return std::make_unique<TabGroupCardBackground>();
}

TabGroupHeaderRimeStyle::TabGroupHeaderRimeStyle(
    views::View* header,
    views::Label* title,
    views::LabelButton* editor_button,
    views::ImageView* collapse_icon)
    : header_(header),
      title_(title),
      editor_button_(editor_button),
      collapse_icon_(collapse_icon),
      default_title_font_(title->font_list()) {
  chevron_ = header_->AddChildViewAt(std::make_unique<views::ImageView>(), 0);
  chevron_->SetImageSize(gfx::Size(kChevronSize, kChevronSize));
  chevron_->SetCanProcessEventsWithinSubtree(false);
  chevron_->GetViewAccessibility().SetIsIgnored(true);
  chevron_->SetVisible(false);

  auto dot = std::make_unique<GroupColorDot>();
  dot->SetProperty(views::kMarginsKey, gfx::Insets::TLBR(0, 4, 0, 7));
  dot->SetVisible(false);
  dot_ = header_->AddChildViewAt(std::move(dot), 1);

  count_ = header_->AddChildView(std::make_unique<views::Label>());
  count_->SetAutoColorReadabilityEnabled(false);
  count_->SetBackgroundColor(SK_ColorTRANSPARENT);
  count_->SetCanProcessEventsWithinSubtree(false);
  count_->GetViewAccessibility().SetIsIgnored(true);
  count_->SetProperty(views::kMarginsKey,
                      gfx::Insets::TLBR(0, 6, 0, kEditorButtonPadding));
  count_->SetVisible(false);
}

TabGroupHeaderRimeStyle::~TabGroupHeaderRimeStyle() = default;

// static
gfx::Insets TabGroupHeaderRimeStyle::GetInsets() {
  return gfx::Insets::TLBR(0, kHeaderLeadingInset, 0, kHeaderTrailingInset);
}

bool TabGroupHeaderRimeStyle::Update(bool enabled, const State& state) {
  const ui::ColorProvider* const color_provider = header_->GetColorProvider();
  if (!enabled || !color_provider) {
    if (!enabled_) {
      return false;
    }
    enabled_ = false;
    chevron_->SetVisible(false);
    dot_->SetVisible(false);
    count_->SetVisible(false);
    title_->SetFontList(default_title_font_);
    title_->SetText(state.title);
    if (editor_button_) {
      InstallChromeEditorButtonHighlight(editor_button_);
    }
    header_->SetBackground(nullptr);
    background_color_.reset();
    chevron_state_.reset();
    return true;
  }
  if (!enabled_) {
    // Drawn as tab titles are: the same font, and with grayscale
    // antialiasing. The label's default background is opaque, which turns on
    // subpixel text, and subpixel text on the translucent sidebar comes out
    // with colored fringes that look oversharpened.
    title_->SetFontList(default_title_font_.DeriveWithSizeDelta(2));
    title_->SetBackgroundColor(SK_ColorTRANSPARENT);
    // The editor button's hover is a rounded square like a tab's close
    // button, not Chrome's circle.
    if (editor_button_) {
      views::HighlightPathGenerator::Install(
          editor_button_,
          std::make_unique<views::RoundRectHighlightPathGenerator>(
              gfx::Insets(), kEditorButtonCornerRadius));
      views::InkDrop::Get(editor_button_)
          ->SetHighlightOpacity(kEditorButtonHoverOpacity);
    }
  }
  enabled_ = true;

  const SkColor dim_color =
      GetFrameTabTitleColor(*color_provider, /*active=*/false,
                            /*hovered=*/false);

  // This runs on every mouse move, so only set the chevron when it changes.
  if (chevron_state_ != std::make_pair(state.collapsed, dim_color)) {
    chevron_state_ = std::make_pair(state.collapsed, dim_color);
    chevron_->SetImage(ui::ImageModel::FromVectorIcon(
        state.collapsed ? kKeyboardArrowRightIcon : kKeyboardArrowDownIcon,
        dim_color, kChevronSize));
    chevron_->SetFlipCanvasOnPaintForRTLUI(state.collapsed);
  }
  chevron_->SetVisible(true);

  static_cast<GroupColorDot*>(dot_.get())->SetColor(state.group_color);
  dot_->SetVisible(true);

  // An untitled group shows how many tabs it has, dimmed.
  if (state.title.empty()) {
    title_->SetText(state.tab_count == 1
                        ? std::u16string(u"1 tab")
                        : base::NumberToString16(state.tab_count) + u" tabs");
    title_->SetEnabledColor(dim_color);
  } else {
    title_->SetText(state.title);
    title_->SetEnabledColor(
        GetFrameTabTitleColor(*color_provider, /*active=*/false,
                              /*hovered=*/state.hovered || state.highlighted));
  }

  if (collapse_icon_) {
    collapse_icon_->SetVisible(false);
  }

  if (editor_button_) {
    editor_button_->SetBorder(
        views::CreateEmptyBorder(gfx::Insets(kEditorButtonPadding)));
    // Chrome sets the highlight to contrast with its colored chip, which
    // makes it black on a dark sidebar; like the close button's, it is white
    // there, and black on light frames.
    views::InkDrop::Get(editor_button_)
        ->SetBaseColor(color_utils::GetColorWithMaxContrast(
            color_provider->GetColor(ui::kColorFrameActive)));
  }

  // A collapsed group shows its tab count where the editor button goes,
  // unless its title already does.
  count_->SetText(base::NumberToString16(state.tab_count));
  count_->SetEnabledColor(dim_color);
  count_->SetVisible(state.collapsed && !state.title.empty() &&
                     !(editor_button_ && editor_button_->GetVisible()));

  // The hovered tab's chip, likewise set only when it changes.
  std::optional<SkColor> background_color;
  if (state.hovered || state.highlighted) {
    background_color =
        GetFrameChipColor(*color_provider, FrameChip::kHoveredTab);
  }
  if (background_color != background_color_) {
    background_color_ = background_color;
    header_->SetBackground(background_color
                               ? views::CreateRoundedRectBackground(
                                     *background_color, GetTabCornerRadius())
                               : nullptr);
  }
  return false;
}

}  // namespace rime

// Rime's hooks in TabGroupView and TabGroupHeaderView, kept here so the
// patches to those files stay small.

bool TabGroupHeaderView::Delegate::UseRimeSidebarStyle() const {
  return false;
}

bool TabGroupView::UseRimeSidebarStyle() const {
  return orientation_ == TabStripOrientation::kVertical && collection_node_ &&
         !is_ephemeral_ && !IsGroupFocused() &&
         GetFocusTransitionRole() == FocusTransitionRole::kNone &&
         GetTabStripCollapseState() ==
             tabs::VerticalTabStripCollapseState::kExpanded;
}

bool TabGroupView::ShouldPaintRimeCard() const {
  return UseRimeSidebarStyle() && !is_collapsed_;
}

void TabGroupHeaderView::InitRimeStyle() {
  if (orientation_ != TabStripOrientation::kVertical) {
    return;
  }
  rime_style_ = std::make_unique<rime::TabGroupHeaderRimeStyle>(
      this, group_header_label_, editor_bubble_button_, collapse_icon_);
  rime_preview_ = std::make_unique<rime::TabGroupPreviewController>(
      this, *delegate_,
      base::BindRepeating(
          [](const TabGroupHeaderView* header) {
            return !header->editor_bubble_tracker_.is_open();
          },
          base::Unretained(this)));
}

bool TabGroupHeaderView::UseRimeStyle() const {
  return rime_style_ && delegate_->IsValid() &&
         delegate_->UseRimeSidebarStyle();
}

void TabGroupHeaderView::UpdateRimeStyle(std::optional<bool> hovered) {
  if (!rime_style_ || !GetColorProvider()) {
    return;
  }
  const bool enabled = UseRimeStyle();
  rime::TabGroupHeaderRimeStyle::State state;
  state.title = tab_group_visual_data_.title();
  if (enabled) {
    state.collapsed = tab_group_visual_data_.is_collapsed();
    state.hovered = hovered.value_or(IsMouseHovered());
    state.highlighted = editor_bubble_tracker_.is_open();
    state.tab_count = delegate_->GetTabGroup().tab_count();
    state.group_color = GetColorProvider()->GetColor(GetTabGroupTabStripColorId(
        tab_group_visual_data_.color(),
        GetWidget() && GetWidget()->ShouldPaintAsActive()));
  }
  if (rime_style_->Update(enabled, state)) {
    // Rime's look just came off; put Chrome's chip back.
    UpdateColors();
  }
}

void TabGroupHeaderView::HideRimePreview() {
  if (rime_preview_) {
    rime_preview_->Hide();
  }
}
