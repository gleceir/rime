// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/window_backdrop_win.h"

#include <dwmapi.h>

#include <memory>
#include <string>

#include "base/command_line.h"
#include "base/containers/flat_map.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/win/registry.h"
#include "base/win/windows_version.h"
#include "chrome/browser/ui/views/rime/window_backdrop_switches.h"
#include "chrome/browser/ui/views/rime/winui_backdrop_win.h"
#include "ui/gfx/color_utils.h"
#include "ui/views/controls/menu/rime_menu_acrylic_win.h"

namespace rime {
namespace {

// What Aside paints over its acrylic, measured over plain backgrounds: a
// light grey veil over the dark material, and a nearly opaque one over the light material.
constexpr SkColor kWinUIDarkTint = SkColorSetARGB(0x36, 0x5B, 0x5B, 0x5B);
constexpr SkColor kWinUILightTint = SkColorSetARGB(0xD7, 0xEF, 0xEF, 0xEF);

using BackdropMap = base::flat_map<HWND, std::unique_ptr<WinUIBackdrop>>;

BackdropMap& GetWinUIBackdrops() {
  static base::NoDestructor<BackdropMap> backdrops;
  return *backdrops;
}

WinUIBackdrop* GetWinUIBackdrop(HWND hwnd) {
  auto it = GetWinUIBackdrops().find(hwnd);
  return it == GetWinUIBackdrops().end() ? nullptr : it->second.get();
}

std::string GetChoice() {
  return base::CommandLine::ForCurrentProcess()->GetSwitchValueASCII(
      kWindowBackdropSwitch);
}

bool WantsWinUIBackdrop() {
  const std::string choice = GetChoice();
  return choice.empty() || choice == kWindowBackdropAcrylic;
}

DWM_SYSTEMBACKDROP_TYPE GetDwmBackdrop() {
  const std::string choice = GetChoice();
  if (choice == kWindowBackdropMica) {
    return DWMSBT_MAINWINDOW;
  }
  if (choice == kWindowBackdropMicaAlt) {
    return DWMSBT_TABBEDWINDOW;
  }
  return DWMSBT_TRANSIENTWINDOW;
}

// The theme before the browser has painted, from the system setting.
bool SystemUsesDarkApps() {
  base::win::RegKey key(
      HKEY_CURRENT_USER,
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      KEY_READ);
  DWORD light = 1;
  return key.ReadValueDW(L"AppsUseLightTheme", &light) == ERROR_SUCCESS &&
         light == 0;
}

void SetDwmBackdrop(HWND hwnd, DWM_SYSTEMBACKDROP_TYPE backdrop) {
  HRESULT hr = DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE,
                                     &backdrop, sizeof(backdrop));
  if (FAILED(hr)) {
    LOG(ERROR) << "Failed to set the window backdrop: " << hr;
  }
}

// A menu's material: the WinUI acrylic, which, unlike DWM's, keeps drawing in
// a window that isn't active, as a menu never is.
bool AttachMenuBackdrop(HWND hwnd, bool dark) {
  // A window with the material already is a browser window, or a popup that
  // already has it: it isn't the menu's to take, or to release later.
  if (GetWinUIBackdrop(hwnd)) {
    return false;
  }
  std::unique_ptr<WinUIBackdrop> backdrop = WinUIBackdrop::Create(hwnd, dark);
  if (!backdrop) {
    return false;
  }
  GetWinUIBackdrops()[hwnd] = std::move(backdrop);
  return true;
}

void ReleaseMenuBackdrop(HWND hwnd) {
  GetWinUIBackdrops().erase(hwnd);
}

}  // namespace

bool SupportsSystemBackdrop() {
  return base::win::GetVersion() >= base::win::Version::WIN11_22H2;
}

void SetSystemBackdrop(HWND hwnd, bool enabled) {
  if (!hwnd || !SupportsSystemBackdrop()) {
    return;
  }
  // Menus stand on acrylic when the windows they open from do.
  views::rime::SetMenuBackdropHooks(
      enabled ? views::rime::MenuBackdropHooks{&AttachMenuBackdrop,
                                               &ReleaseMenuBackdrop}
              : views::rime::MenuBackdropHooks());

  if (!enabled) {
    ReleaseSystemBackdrop(hwnd);
    SetDwmBackdrop(hwnd, DWMSBT_MAINWINDOW);
    return;
  }

  if (WantsWinUIBackdrop()) {
    if (GetWinUIBackdrop(hwnd)) {
      return;
    }
    if (std::unique_ptr<WinUIBackdrop> backdrop =
            WinUIBackdrop::Create(hwnd, SystemUsesDarkApps())) {
      GetWinUIBackdrops()[hwnd] = std::move(backdrop);
      // The WinUI material replaces DWM's, as in Aside.
      SetDwmBackdrop(hwnd, DWMSBT_NONE);
      return;
    }
  }
  SetDwmBackdrop(hwnd, GetDwmBackdrop());
}

void ReleaseSystemBackdrop(HWND hwnd) {
  GetWinUIBackdrops().erase(hwnd);
}

void UpdateSystemBackdropTheme(HWND hwnd, SkColor frame_color) {
  WinUIBackdrop* backdrop = GetWinUIBackdrop(hwnd);
  const bool dark = color_utils::IsDark(frame_color);
  if (!backdrop || backdrop->IsDark() == dark) {
    return;
  }
  // The old material has to go before the new one takes the window.
  GetWinUIBackdrops().erase(hwnd);
  if (std::unique_ptr<WinUIBackdrop> replacement =
          WinUIBackdrop::Create(hwnd, dark)) {
    GetWinUIBackdrops()[hwnd] = std::move(replacement);
  } else {
    SetDwmBackdrop(hwnd, GetDwmBackdrop());
  }
}

SkColor GetBackdropTint(HWND hwnd, SkColor frame_color) {
  const bool dark = color_utils::IsDark(frame_color);
  if (GetWinUIBackdrop(hwnd)) {
    return dark ? kWinUIDarkTint : kWinUILightTint;
  }
  if (GetDwmBackdrop() != DWMSBT_TRANSIENTWINDOW) {
    return SkColorSetA(frame_color, dark ? 0x33 : 0x40);
  }
  if (!dark) {
    return SkColorSetA(frame_color, 0x73);
  }
  // Dark acrylic already greys what is behind the window. A tint close to
  // black dims it without greying it further, so the colors behind the window
  // still show.
  return SkColorSetA(
      color_utils::AlphaBlend(frame_color, SK_ColorBLACK, 0.3f), 0x60);
}

}  // namespace rime
