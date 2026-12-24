// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef UI_VIEWS_CONTROLS_MENU_RIME_MENU_ACRYLIC_WIN_H_
#define UI_VIEWS_CONTROLS_MENU_RIME_MENU_ACRYLIC_WIN_H_

#include <windows.h>

#include "ui/views/views_export.h"

namespace views {

class Widget;

namespace rime {

// Rime's menus stand on the acrylic the browser window does, as Windows' own
// menus stand on theirs. DWM's backdrops only draw while their window is
// active, which a menu never is, so the browser lends menus the material it
// draws its windows with, kept active.
struct MenuBackdropHooks {
  // Puts the material behind `hwnd`, light or `dark`. Returns false when it
  // can't, and the menu stays opaque.
  bool (*attach)(HWND hwnd, bool dark) = nullptr;
  // Takes it away again, before the window goes.
  void (*release)(HWND hwnd) = nullptr;
};

// Set by the browser with the window's material, and cleared when the
// material is turned off (Settings > Appearance > Translucent window).
VIEWS_EXPORT void SetMenuBackdropHooks(const MenuBackdropHooks& hooks);

// Whether new menus get the material.
VIEWS_EXPORT bool ShouldUseAcrylicMenus();

// Puts the material behind a menu's window. Menus drawn without the GPU are
// layered windows, which can't have it. Bubbles and tooltips use these too.
void ApplyMenuAcrylic(Widget* widget, bool dark);
void ReleaseMenuAcrylic(const Widget* widget);

// Whether `widget`, a menu's, has the material behind it, so its background
// should be a tint rather than opaque.
VIEWS_EXPORT bool MenuHasAcrylic(const Widget* widget);

}  // namespace rime
}  // namespace views

#endif  // UI_VIEWS_CONTROLS_MENU_RIME_MENU_ACRYLIC_WIN_H_
