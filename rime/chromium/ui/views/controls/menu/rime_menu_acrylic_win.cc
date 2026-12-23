// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "ui/views/controls/menu/rime_menu_acrylic_win.h"

#include "base/containers/flat_map.h"
#include "base/no_destructor.h"
#include "base/win/windows_version.h"
#include "ui/views/widget/widget.h"
#include "ui/views/win/hwnd_util.h"

namespace views::rime {
namespace {

MenuBackdropHooks& GetHooks() {
  static MenuBackdropHooks hooks;
  return hooks;
}

// The menus with the material, and their windows, which may be gone by the
// time the material is released.
base::flat_map<const Widget*, HWND>& GetMenus() {
  static base::NoDestructor<base::flat_map<const Widget*, HWND>> menus;
  return *menus;
}

}  // namespace

void SetMenuBackdropHooks(const MenuBackdropHooks& hooks) {
  GetHooks() = hooks;
}

bool ShouldUseAcrylicMenus() {
  return GetHooks().attach &&
         base::win::GetVersion() >= base::win::Version::WIN11_22H2;
}

void ApplyMenuAcrylic(Widget* widget, bool dark) {
  HWND hwnd = HWNDForWidget(widget);
  if (!hwnd || !ShouldUseAcrylicMenus() || GetMenus().contains(widget) ||
      (::GetWindowLong(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED)) {
    return;
  }
  if (GetHooks().attach(hwnd, dark)) {
    GetMenus()[widget] = hwnd;
  }
}

void ReleaseMenuAcrylic(const Widget* widget) {
  auto it = GetMenus().find(widget);
  if (it == GetMenus().end()) {
    return;
  }
  const HWND hwnd = it->second;
  GetMenus().erase(it);
  if (GetHooks().release) {
    GetHooks().release(hwnd);
  }
}

bool MenuHasAcrylic(const Widget* widget) {
  return GetMenus().contains(widget);
}

}  // namespace views::rime
