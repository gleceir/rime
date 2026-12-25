// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/page_color.h"

#include <memory>

#include "base/functional/bind.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/common/webui_url_constants.h"
#include "content/public/common/url_constants.h"
#include "ui/base/class_properties.h"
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
#include "url/gurl.h"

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
DEFINE_UI_CLASS_PROPERTY_KEY(bool, kGlassPageKey, false)

// Black over the window material: a little more than a fifth on a dark
// window, a touch on a light one.
constexpr SkColor kGlassPageDarkTint = SkColorSetARGB(0x38, 0x00, 0x00, 0x00);
constexpr SkColor kGlassPageLightTint = SkColorSetARGB(0x0F, 0x00, 0x00, 0x00);
// Roughly what those give over Rime's acrylic, which is about #252525 dark
// and #EEEEEE light.
constexpr SkColor kGlassPageDarkColor = SkColorSetRGB(0x1D, 0x1D, 0x1F);
constexpr SkColor kGlassPageLightColor = SkColorSetRGB(0xE0, 0xE0, 0xE2);

// Neutral grey, so hover and press feedback shows on both the page color and
// the window material beside it, which share these colors.
constexpr SkColor kInkDropBase = SkColorSetRGB(0x80, 0x80, 0x80);

// Colors that keep the values they have without the page color. Chrome saves
// the avatar colors as the profile's (GetDefaultAvatarColors()), and a change
// to them rebuilds the profile's shortcut icon, which refreshes every icon on
// the desktop: following the page color, that happened on each tab switch.
// The rest are colors the sidebar shares with the toolbar's mixers.
constexpr ui::ColorId kBaseColorIds[] = {
    kColorAvatarStroke,
    kColorAvatarFillForContrast,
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
    // The address bar at rest has no box of its own.
    kColorLocationBarBackground,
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
  // Icons are dimmer than text, as Zen's are (70% of its 80% text color):
  // anti-aliased strokes look smoother at lower contrast. Hovered and pressed
  // icons brighten to the text color.
  const SkColor icon = color_utils::AlphaBlend(fg, bg, SkAlpha{0x8F});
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
  // A highlight behind page action icons, like the toolbar buttons' hover:
  // Chrome paints it behind an icon while it is hovered or its bubble is
  // open, so it can't be the text color.
  mixer[kColorOmniboxActionIconHover] = {hover};
  // The solid background behind an icon while its bubble is open, under that
  // highlight: the toolbar, so it doesn't stand out from the page color.
  mixer[kColorOmniboxIconBackground] = {bg};
  mixer[kColorOmniboxIconBackgroundTonal] = {bg};
  mixer[kColorOmniboxActionIconInactive] = {inactive};
  mixer[kColorOmniboxIconHover] = {hover};
  mixer[kColorOmniboxIconPressed] = {ripple};
  mixer[kColorLocationBarBackgroundHovered] = {
      SkColorSetA(fg, color_utils::IsDark(bg) ? 0x1F : 0x14)};
  mixer[kColorLocationBarClearAllButtonIcon] = {icon};

  // The focused address bar and its suggestions share one panel, a step away
  // from the page color, as Aside's is. Colors that Chrome derives from these
  // are set here too, since a later mixer does not reach them.
  const SkColor panel = color_utils::AlphaBlend(
      fg, bg, color_utils::IsDark(bg) ? SkAlpha{0x1A} : SkAlpha{0x12});
  const SkColor panel_fg = GetPageColorForeground(panel);
  const auto on_panel = [&](SkAlpha alpha) {
    return color_utils::AlphaBlend(panel_fg, panel, alpha);
  };
  const SkColor panel_text = on_panel(0xF0);
  const SkColor panel_dimmed = on_panel(0x99);
  const SkColor panel_url = on_panel(0xB8);
  const SkColor panel_icon = on_panel(0xCC);
  const SkColor panel_hovered = on_panel(0x0F);
  const SkColor panel_selected = on_panel(0x1C);
  mixer[kColorOmniboxResultsBackground] = {panel};
  mixer[kColorOmniboxResultsBackgroundIph] = {panel_hovered};
  mixer[kColorOmniboxResultsBackgroundHovered] = {panel_hovered};
  mixer[kColorOmniboxResultsBackgroundHoverOverlay] = {
      SkColorSetA(panel_fg, 0x0F)};
  mixer[kColorOmniboxResultsBackgroundSelected] = {panel_selected};
  mixer[kColorOmniboxResultsTextSelected] = {panel_text};
  mixer[kColorOmniboxResultsTextDimmed] = {panel_dimmed};
  mixer[kColorOmniboxResultsTextDimmedSelected] = {panel_dimmed};
  mixer[kColorOmniboxResultsUrl] = {panel_url};
  mixer[kColorOmniboxResultsUrlSelected] = {panel_url};
  mixer[kColorOmniboxResultsIcon] = {panel_icon};
  mixer[kColorOmniboxResultsIconSelected] = {panel_icon};
  mixer[kColorOmniboxResultsIconHovered] = {SkColorSetA(panel_icon, 0x21)};
  mixer[kColorOmniboxResultsButtonBorder] = {on_panel(0x3A)};
  mixer[kColorOmniboxResultsButtonIcon] = {panel_icon};
  mixer[kColorOmniboxResultsButtonIconSelected] = {panel_icon};
  mixer[kColorOmniboxResultsButtonInkDrop] = {panel_fg};
  mixer[kColorOmniboxResultsButtonInkDropSelected] = {panel_fg};
  mixer[kColorOmniboxResultsButtonInkDropRowHovered] = {
      SkColorSetA(panel_fg, 0x14)};
  mixer[kColorOmniboxResultsButtonInkDropSelectedRowHovered] = {
      SkColorSetA(panel_fg, 0x24)};
  mixer[kColorOmniboxResultsButtonInkDropRowSelected] = {
      SkColorSetA(panel_fg, 0x14)};
  mixer[kColorOmniboxResultsButtonInkDropSelectedRowSelected] = {
      SkColorSetA(panel_fg, 0x24)};
  mixer[kColorOmniboxKeywordSelected] = {panel_text};
  mixer[kColorOmniboxKeywordSeparator] = {on_panel(0x3A)};

  // The find bar opens below the toolbar, so it is the same panel as the
  // address bar's suggestions rather than Chrome's fixed surface color.
  mixer[kColorFindBarBackground] = {panel};
  mixer[kColorFindBarForeground] = {panel_text};
  mixer[kColorFindBarMatchCount] = {panel_dimmed};
  mixer[kColorFindBarButtonIcon] = {panel_icon};
  mixer[kColorFindBarButtonIconHovered] = {panel_text};
  mixer[kColorFindBarButtonIconDisabled] = {on_panel(0x61)};

  for (const ui::ColorId id : kBaseColorIds) {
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

bool IsNewTabPageUrl(const GURL& url) {
  return url.SchemeIs(content::kChromeUIScheme) &&
         (url.host() == chrome::kChromeUINewTabHost ||
          url.host() == chrome::kChromeUINewTabPageHost);
}

bool IsGlassPage(const views::Widget* widget) {
  const views::Widget* const top =
      widget ? widget->GetTopLevelWidget() : nullptr;
  const views::View* const root = top ? top->GetRootView() : nullptr;
  return root && root->GetProperty(kGlassPageKey);
}

bool SetGlassPage(views::Widget* widget, bool glass) {
  views::View* const root = widget ? widget->GetRootView() : nullptr;
  if (!root || IsGlassPage(widget) == glass) {
    return false;
  }
  root->SetProperty(kGlassPageKey, glass);
  return true;
}

SkColor GetGlassPageTint(bool dark) {
  return dark ? kGlassPageDarkTint : kGlassPageLightTint;
}

SkColor GetGlassPageColor(bool dark) {
  return dark ? kGlassPageDarkColor : kGlassPageLightColor;
}

}  // namespace rime
