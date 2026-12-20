// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/frame_chip_colors.h"

#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/color_utils.h"

namespace rime {
namespace {

// White alpha over a dark frame. Dark material is close to black, so a little
// white goes a long way.
SkAlpha GetDarkAlpha(FrameChip chip) {
  switch (chip) {
    case FrameChip::kPinnedTab:
      return 0x14;
    case FrameChip::kPinnedTabHovered:
    case FrameChip::kHoveredTab:
      return 0x1F;
    case FrameChip::kLocationBar:
      return 0x1F;
    case FrameChip::kLocationBarHovered:
      return 0x2B;
    case FrameChip::kSelectedTab:
      return 0x33;
  }
}

// White alpha over a light frame, which is already pale, so it takes more.
SkAlpha GetLightAlpha(FrameChip chip) {
  switch (chip) {
    case FrameChip::kPinnedTab:
      return 0x59;
    case FrameChip::kPinnedTabHovered:
    case FrameChip::kHoveredTab:
      return 0x80;
    case FrameChip::kLocationBar:
      return 0x99;
    case FrameChip::kLocationBarHovered:
      return 0xB8;
    case FrameChip::kSelectedTab:
      return 0xE0;
  }
}

}  // namespace

SkColor GetFrameChipColor(const ui::ColorProvider& color_provider,
                          FrameChip chip) {
  const bool dark =
      color_utils::IsDark(color_provider.GetColor(ui::kColorFrameActive));
  return SkColorSetA(SK_ColorWHITE,
                     dark ? GetDarkAlpha(chip) : GetLightAlpha(chip));
}

SkColor GetFrameTabColor(const ui::ColorProvider& color_provider,
                         bool active,
                         bool selected,
                         bool pinned,
                         float hover) {
  if (active) {
    return GetFrameChipColor(color_provider, FrameChip::kSelectedTab);
  }
  if (selected) {
    return GetFrameChipColor(color_provider, FrameChip::kHoveredTab);
  }
  const SkColor resting =
      pinned ? GetFrameChipColor(color_provider, FrameChip::kPinnedTab)
             : SkColorSetA(GetFrameChipColor(color_provider,
                                             FrameChip::kHoveredTab),
                           SK_AlphaTRANSPARENT);
  const SkColor hovered = GetFrameChipColor(
      color_provider,
      pinned ? FrameChip::kPinnedTabHovered : FrameChip::kHoveredTab);
  return gfx::Tween::ColorValueBetween(hover, resting, hovered);
}

SkColor GetTabEdgeColor(const ui::ColorProvider& color_provider,
                        bool pinned,
                        bool active) {
  // Light edges read as a lit rim on a dark frame, dark ones as a crease on a
  // light frame.
  if (color_utils::IsDark(color_provider.GetColor(ui::kColorFrameActive))) {
    return SkColorSetA(SK_ColorWHITE, !pinned ? 0x0F : active ? 0x26 : 0x12);
  }
  return SkColorSetA(SK_ColorBLACK, !pinned ? 0x0F : active ? 0x1F : 0x12);
}

SkColor GetFrameTabTitleColor(const ui::ColorProvider& color_provider,
                              bool active,
                              bool hovered) {
  const bool dark =
      color_utils::IsDark(color_provider.GetColor(ui::kColorFrameActive));
  const SkColor active_color =
      dark ? SkColorSetRGB(0xFA, 0xFA, 0xFA) : SkColorSetRGB(0x0F, 0x0F, 0x0F);
  if (active) {
    return active_color;
  }
  const SkColor inactive_color =
      dark ? SkColorSetRGB(0xAF, 0xAF, 0xAF) : SkColorSetRGB(0x60, 0x60, 0x60);
  return hovered ? color_utils::AlphaBlend(active_color, inactive_color, 0.5f)
                 : inactive_color;
}

}  // namespace rime
