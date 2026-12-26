// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_RIME_DESIGN_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_RIME_DESIGN_H_

// Rime's shared design values: motion, elevation, corners, fills on acrylic
// and the type scale. New views take their numbers from here, so they sit
// with the existing ones without matching them by hand. Most come from Dia's
// XAML (section 7 of reference/dia/DIA-RESEARCH.md); sizes of the window
// itself stay in aside_metrics.h.

#include <algorithm>
#include <array>

#include "base/time/time.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/font.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/shadow_value.h"

namespace rime {

// --- Motion -------------------------------------------------------------------
//
// Every animation turns off with Windows' Animation effects setting: use
// Animates() before starting one, or Motion() for a duration that drops to
// zero.

// A small thing fading or swapping in place: an icon, a hover state.
inline constexpr base::TimeDelta kMotionQuick = base::Milliseconds(120);
// A surface appearing: its fade (Dia's popovers, 140 ms) ...
inline constexpr base::TimeDelta kMotionFadeIn = base::Milliseconds(140);
// ... and its scale and rise, or a thing landing where it was dropped.
inline constexpr base::TimeDelta kMotionMove = base::Milliseconds(180);
// A surface leaving, a little faster than it came.
inline constexpr base::TimeDelta kMotionFadeOut = base::Milliseconds(150);
// A toast, which arrives with a little more presence than a popover.
inline constexpr base::TimeDelta kMotionToastIn = base::Milliseconds(200);
// Scrolling a list to a row.
inline constexpr base::TimeDelta kMotionScroll = base::Milliseconds(220);
// Dia's "pop" for badges and icons that arrive (see PopScale()).
inline constexpr base::TimeDelta kMotionPop = base::Milliseconds(340);

// A popover starts this small and this far below where it settles.
inline constexpr float kPopoverStartScale = 0.96f;
inline constexpr int kPopoverRise = 8;
// A dialog starts this large and settles down to size.
inline constexpr float kDialogStartScale = 1.05f;

inline bool Animates() {
  return gfx::Animation::ShouldRenderRichAnimation();
}

// `duration`, or none while Windows' animations are off.
inline base::TimeDelta Motion(base::TimeDelta duration) {
  return Animates() ? duration : base::TimeDelta();
}

// Dia's pop at `t` (0 to 1): a scale of 0 → 1.18 → 0.97 → 1, eased out to the
// peak and linear after it.
inline float PopScale(double t) {
  constexpr double kPeakAt = 0.43;
  constexpr double kDipAt = 0.71;
  if (t <= kPeakAt) {
    return gfx::Tween::FloatValueBetween(
        gfx::Tween::CalculateValue(gfx::Tween::EASE_OUT, t / kPeakAt), 0.0f,
        1.18f);
  }
  if (t <= kDipAt) {
    return gfx::Tween::FloatValueBetween((t - kPeakAt) / (kDipAt - kPeakAt),
                                         1.18f, 0.97f);
  }
  return gfx::Tween::FloatValueBetween((t - kDipAt) / (1.0 - kDipAt), 0.97f,
                                       1.0f);
}

// --- Elevation ----------------------------------------------------------------
//
// How far a surface floats above the window, lowest first. Dia's Z values are
// in brackets. The page card stays the highest thing in the window (Dia's 60);
// page_panel_border_view.cc draws its shadow.

enum class Elevation {
  // Peek's card over the dimmed page [16].
  kRaised,
  // Toasts [24].
  kToast,
  // Something picked up or flying: the download card [32].
  kLifted,
  // The floating address bar and the Ctrl+Tab panel, which hold the
  // pointer's attention while they're open.
  kFloating,
};

inline gfx::ShadowValues GetShadows(Elevation elevation) {
  switch (elevation) {
    case Elevation::kRaised:
      return gfx::ShadowValue::MakeShadowValues(
          16, SkColorSetA(SK_ColorBLACK, 0x3D),
          SkColorSetA(SK_ColorBLACK, 0x29));
    case Elevation::kToast:
      return {gfx::ShadowValue(gfx::Vector2d(0, 6), 20,
                               SkColorSetA(SK_ColorBLACK, 0x40)),
              gfx::ShadowValue(gfx::Vector2d(0, 1), 4,
                               SkColorSetA(SK_ColorBLACK, 0x2E))};
    case Elevation::kLifted:
      return {gfx::ShadowValue(gfx::Vector2d(0, 8), 24,
                               SkColorSetA(SK_ColorBLACK, 0x40)),
              gfx::ShadowValue(gfx::Vector2d(0, 1), 4,
                               SkColorSetA(SK_ColorBLACK, 0x33))};
    case Elevation::kFloating:
      return {gfx::ShadowValue(gfx::Vector2d(0, 12), 48,
                               SkColorSetA(SK_ColorBLACK, 0x80)),
              gfx::ShadowValue(gfx::Vector2d(0, 2), 8,
                               SkColorSetA(SK_ColorBLACK, 0x4D))};
  }
}

// --- Corners ------------------------------------------------------------------

// List rows and small buttons.
inline constexpr int kRadiusRow = 4;
// Header buttons, thumbnails.
inline constexpr int kRadiusControl = 6;
// Cards, menus and popovers, and the page panel (kPagePanelCornerRadius).
inline constexpr int kRadiusCard = 8;
// Larger floating surfaces: the floating address bar, Peek.
inline constexpr int kRadiusLarge = 12;
// Panels that hold cards: the Ctrl+Tab panel.
inline constexpr int kRadiusPanel = 24;

// The radius of a shape `inset` DIPs inside one with `outer` corners, so the
// two curves stay the same distance apart (a radius 7 surface inside a radius
// 8 card with a 1 DIP outline). A ring `inset` outside takes a negative inset.
inline constexpr int ConcentricRadius(int outer, int inset) {
  return std::max(0, outer - inset);
}

// --- Fills on acrylic ---------------------------------------------------------
//
// Over acrylic, washes of black (light) or white (dark) pick up the tint
// behind them where solid grays wouldn't. Arc's translucent gray scale:
// step 1 is the faintest, 12 nearly opaque.

inline SkColor GrayA(int step, bool dark) {
  // Alphas of black on light and of white on dark, steps 1 to 12.
  static constexpr std::array<SkAlpha, 12> kLight = {
      0x03, 0x08, 0x0D, 0x12, 0x17, 0x1C, 0x24, 0x38, 0x70, 0x7A, 0x8F, 0xE8};
  static constexpr std::array<SkAlpha, 12> kDark = {
      0x00, 0x08, 0x0F, 0x14, 0x1A, 0x21, 0x2B, 0x40, 0x63, 0x73, 0x96, 0xEB};
  const size_t i = static_cast<size_t>(std::clamp(step, 1, 12) - 1);
  return dark ? SkColorSetA(SK_ColorWHITE, kDark[i])
              : SkColorSetA(SK_ColorBLACK, kLight[i]);
}

// A control's wash: none at rest, a faint one hovered, a stronger one
// pressed, as on the tab row's buttons (8%) and the hover card's (14%).
// Applied to the control's own foreground color as an alpha.
inline constexpr SkAlpha kHoverAlpha = 0x14;
inline constexpr SkAlpha kPressedAlpha = 0x24;
// A disabled control is drawn at this opacity.
inline constexpr float kDisabledOpacity = 0.4f;

// Rime's floating acrylic: the blurred page under the window acrylic's tint
// (Aside's #171717 dark, #F3F3F3 light), with a faint outline. The floating
// address bar, toasts, the Ctrl+Tab panel and the off-screen tabs pill use it.
inline SkColor GetFloatingFill(bool dark) {
  return dark ? SkColorSetARGB(0xCC, 0x17, 0x17, 0x17)
              : SkColorSetARGB(0xCC, 0xF3, 0xF3, 0xF3);
}

inline SkColor GetFloatingOutline(bool dark) {
  return GrayA(4, dark);
}

// --- Type ---------------------------------------------------------------------
//
// Segoe UI Variable throughout, in these sizes (DIPs).

// Small labels on separators and chips ("Clear").
inline constexpr int kTextTiny = 10;
// Counts, subtitles, section headers in menus.
inline constexpr int kTextSmall = 11;
// Secondary text, popover headings (semibold).
inline constexpr int kTextCaption = 12;
// Toasts, download titles, the body of floating surfaces.
inline constexpr int kTextBody = 13;
// List rows.
inline constexpr int kTextRow = 14;
// Settings section headers (semibold).
inline constexpr int kTextHeading = 16;
// Settings pane titles (semibold).
inline constexpr int kTextTitle = 20;

// `base` at `size` DIPs, and `weight` if given.
inline gfx::FontList WithTextSize(
    const gfx::FontList& base,
    int size,
    gfx::Font::Weight weight = gfx::Font::Weight::INVALID) {
  gfx::FontList font = base.DeriveWithSizeDelta(size - base.GetFontSize());
  return weight == gfx::Font::Weight::INVALID ? font
                                              : font.DeriveWithWeight(weight);
}

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_RIME_DESIGN_H_
