// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/page_color.h"

#include <memory>

#include "base/functional/bind.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "ui/base/class_property.h"
#include "ui/color/color_id.h"
#include "ui/color/color_mixer.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/color_provider_manager.h"
#include "ui/color/color_recipe.h"
#include "ui/gfx/color_utils.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace rime {
namespace {

// The page color of a window, kept on its root view.
struct PageColor {
  SkColor color;
};

}  // namespace
}  // namespace rime

DEFINE_UI_CLASS_PROPERTY_TYPE(rime::PageColor*)

namespace rime {

namespace {

DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(PageColor, kPageColorKey)

// Neutral grey, so hover and press feedback shows on both the page color and
// the window material beside it, which share these colors.
constexpr SkColor kInkDropBase = SkColorSetRGB(0x80, 0x80, 0x80);

// Colors the sidebar shares with the toolbar's mixers. They keep the values
// they have without the page color.
constexpr ui::ColorId kSidebarColorIds[] = {
    kColorTabBackgroundActiveFrameActive,
    kColorTabBackgroundActiveFrameInactive,
    kColorTabBackgroundInactiveFrameActive,
    kColorTabBackgroundInactiveFrameInactive,
    kColorTabBackgroundInactiveHoverFrameActive,
    kColorTabBackgroundInactiveHoverFrameInactive,
    kColorTabBackgroundSelectedFrameActive,
    kColorTabBackgroundSelectedFrameInactive,
    kColorTabBackgroundSelectedHoverFrameActive,
    kColorTabBackgroundSelectedHoverFrameInactive,
    kColorTabForegroundActiveFrameActive,
    kColorTabForegroundActiveFrameInactive,
    kColorTabForegroundInactiveFrameActive,
    kColorTabForegroundInactiveFrameInactive,
    kColorTabForegroundInactiveHoverFrameActive,
    kColorTabForegroundInactiveHoverFrameInactive,
    kColorTabDividerFrameActive,
    kColorTabDividerFrameInactive,
    kColorTabStrokeFrameActive,
    kColorTabStrokeFrameInactive,
    kColorTabOutline,
    kColorTabGroupEphemeralHeaderBackgroundFrameActive,
    kColorTabGroupEphemeralHeaderBackgroundFrameInactive,
    kColorTabGroupEphemeralHeaderForegroundFrameActive,
    kColorTabGroupEphemeralHeaderForegroundFrameInactive,
    kColorTabSearchButtonCRForegroundFrameActive,
    kColorTabSearchButtonCRForegroundFrameInactive,
    kColorTabStripControlButtonInkDrop,
    kColorTabStripControlButtonInkDropFrameInactive,
    kColorTabStripControlButtonInkDropRipple,
    kColorTabStripControlButtonInkDropRippleFrameInactive,
    kColorNewTabButtonBackgroundFrameActive,
    kColorNewTabButtonBackgroundFrameInactive,
    kColorNewTabButtonCRBackgroundFrameActive,
    kColorNewTabButtonCRBackgroundFrameInactive,
    kColorNewTabButtonCRForegroundFrameActive,
    kColorNewTabButtonCRForegroundFrameInactive,
    kColorNewTabButtonFocusRing,
    kColorNewTabButtonForegroundFrameActive,
    kColorNewTabButtonForegroundFrameInactive,
    kColorNewTabButtonInkDropFrameActive,
    kColorNewTabButtonInkDropFrameInactive,
    kColorVerticalTabPinnedOutline,
    kColorVerticalTabStripShadow,
    // The sidebar outline and the new tab row.
    kColorToolbarContentAreaSeparator,
    kColorToolbarButtonIconDisabled,
    // The focused address bar and its suggestions keep their own colors.
    kColorLocationBarBackground,
    kColorOmniboxResultsBackground,
    kColorOmniboxResultsBackgroundHovered,
    kColorSearchboxForeground,
    kColorSearchboxPlaceholder,
    kColorSearchboxResultsForeground,
    kColorSearchboxResultsForegroundDimmed,
    // The status bubble sits over the page, not on the toolbar.
    kColorStatusBubbleShadow,
};

bool HasPageColor(const ui::ColorProviderKey& key) {
  return !key.app_controller && key.app_background_color.has_value() &&
         key.forced_colors == ui::ColorProviderKey::ForcedColors::kNone &&
         key.contrast_mode == ui::ColorProviderKey::ContrastMode::kNormal;
}

void AddPageColorMixer(ui::ColorProvider* provider,
                       const ui::ColorProviderKey& key) {
  if (!HasPageColor(key)) {
    return;
  }

  // The same window without the page color, for the colors that stay.
  ui::ColorProviderKey base_key = key;
  base_key.app_background_color.reset();
  const ui::ColorProvider* const base =
      ui::ColorProviderManager::Get().GetColorProviderFor(base_key);

  const SkColor bg = SkColorSetA(*key.app_background_color, SK_AlphaOPAQUE);
  const SkColor fg = GetPageColorForeground(bg);
  const SkColor text = color_utils::AlphaBlend(fg, bg, SkAlpha{0xF0});
  const SkColor icon = color_utils::AlphaBlend(fg, bg, SkAlpha{0xCC});
  const SkColor dimmed = color_utils::AlphaBlend(fg, bg, SkAlpha{0x99});
  const SkColor inactive = color_utils::AlphaBlend(fg, bg, SkAlpha{0x61});
  const SkColor separator = color_utils::AlphaBlend(fg, bg, SkAlpha{0x3A});
  const SkColor hover = SkColorSetA(kInkDropBase, 0x33);
  const SkColor ripple = SkColorSetA(kInkDropBase, 0x4D);

  ui::ColorMixer& mixer = provider->AddMixer();

  // Set first, so that colors Chrome derives from the toolbar, like the
  // bookmark bar, infobars and side panel, follow it.
  mixer[kColorToolbar] = {bg};

  mixer[kColorToolbarText] = {text};
  mixer[kColorToolbarButtonText] = {text};
  mixer[kColorToolbarButtonIcon] = {icon};
  mixer[kColorToolbarButtonIconHovered] = {text};
  mixer[kColorToolbarButtonIconPressed] = {text};
  mixer[kColorToolbarButtonIconInactive] = {inactive};
  mixer[kColorToolbarSeparator] = {separator};
  mixer[kColorToolbarSeparatorDefault] = {separator};
  mixer[kColorToolbarExtensionSeparatorEnabled] = {separator};
  mixer[kColorToolbarInkDrop] = {kInkDropBase};
  mixer[kColorToolbarInkDropHover] = {hover};
  mixer[kColorToolbarInkDropRipple] = {ripple};

  mixer[kColorOmniboxText] = {text};
  mixer[kColorOmniboxTextDimmed] = {dimmed};
  mixer[kColorOmniboxActionIcon] = {icon};
  mixer[kColorOmniboxActionIconHover] = {text};
  mixer[kColorOmniboxActionIconInactive] = {inactive};
  mixer[kColorOmniboxIconHover] = {hover};
  mixer[kColorOmniboxIconPressed] = {ripple};
  mixer[kColorLocationBarBackgroundHovered] = {
      SkColorSetA(fg, color_utils::IsDark(bg) ? 0x1F : 0x14)};
  mixer[kColorLocationBarClearAllButtonIcon] = {icon};

  for (const ui::ColorId id : kSidebarColorIds) {
    mixer[id] = {base->GetColor(id)};
  }
}

}  // namespace

std::optional<SkColor> GetPageColor(const views::Widget* widget) {
  const views::Widget* const top =
      widget ? widget->GetTopLevelWidget() : nullptr;
  const views::View* const root = top ? top->GetRootView() : nullptr;
  const PageColor* const page_color =
      root ? root->GetProperty(kPageColorKey) : nullptr;
  return page_color ? std::make_optional(page_color->color) : std::nullopt;
}

bool SetPageColor(views::Widget* widget, std::optional<SkColor> color) {
  views::View* const root = widget ? widget->GetRootView() : nullptr;
  if (!root || GetPageColor(widget) == color) {
    return false;
  }
  if (color) {
    root->SetProperty(kPageColorKey,
                      std::make_unique<PageColor>(PageColor{*color}));
  } else {
    root->ClearProperty(kPageColorKey);
  }
  return true;
}

void ApplyPageColorToKey(const views::Widget* widget,
                         ui::ColorProviderKey& key) {
  if (key.app_controller) {
    return;
  }
  if (const std::optional<SkColor> color = GetPageColor(widget)) {
    key.app_background_color = color;
  }
}

void EnsurePageColorMixerRegistered() {
  static bool registered = false;
  if (registered) {
    return;
  }
  registered = true;
  ui::ColorProviderManager::Get().AppendColorProviderInitializer(
      base::BindRepeating(&AddPageColorMixer));
}

SkColor GetPageColorForeground(SkColor background) {
  return color_utils::IsDark(background) ? SkColorSetRGB(0xE8, 0xEA, 0xED)
                                         : SkColorSetRGB(0x1F, 0x1F, 0x1F);
}

}  // namespace rime
