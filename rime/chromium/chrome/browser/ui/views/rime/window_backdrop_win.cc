// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/window_backdrop_win.h"

#include <dwmapi.h>

#include <string>

#include "base/command_line.h"
#include "base/logging.h"
#include "base/win/windows_version.h"
#include "chrome/browser/ui/views/rime/window_backdrop_switches.h"
#include "ui/gfx/color_utils.h"

namespace rime {
namespace {

DWM_SYSTEMBACKDROP_TYPE GetChosenBackdrop() {
  const std::string choice =
      base::CommandLine::ForCurrentProcess()->GetSwitchValueASCII(
          kWindowBackdropSwitch);
  if (choice == kWindowBackdropMica) {
    return DWMSBT_MAINWINDOW;
  }
  if (choice == kWindowBackdropMicaAlt) {
    return DWMSBT_TABBEDWINDOW;
  }
  return DWMSBT_TRANSIENTWINDOW;
}

}  // namespace

bool SupportsSystemBackdrop() {
  return base::win::GetVersion() >= base::win::Version::WIN11_22H2;
}

void SetSystemBackdrop(HWND hwnd, bool enabled) {
  if (!hwnd || !SupportsSystemBackdrop()) {
    return;
  }

  DWM_SYSTEMBACKDROP_TYPE backdrop =
      enabled ? GetChosenBackdrop() : DWMSBT_MAINWINDOW;
  HRESULT hr = DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE,
                                     &backdrop, sizeof(backdrop));
  if (FAILED(hr)) {
    LOG(ERROR) << "Failed to set the window backdrop: " << hr;
  }
}

SkColor GetBackdropTint(SkColor frame_color) {
  const bool dark = color_utils::IsDark(frame_color);
  if (GetChosenBackdrop() != DWMSBT_TRANSIENTWINDOW) {
    return SkColorSetA(frame_color, dark ? 0x33 : 0x40);
  }
  if (!dark) {
    return SkColorSetA(frame_color, 0x73);
  }
  // Dark acrylic already greys what is behind the window. A tint close to
  // black dims it without greying it further, so the colors behind the window
  // still show, as in Aside: a #181142 wallpaper comes out near #2a2644.
  return SkColorSetA(
      color_utils::AlphaBlend(frame_color, SK_ColorBLACK, 0.3f), 0x60);
}

}  // namespace rime
