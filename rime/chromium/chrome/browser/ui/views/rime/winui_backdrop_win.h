// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_WINUI_BACKDROP_WIN_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_WINUI_BACKDROP_WIN_H_

#include <windows.h>

#include <memory>

namespace rime {

// The window material Aside uses: WinUI's DesktopAcrylicController, from the
// Windows App SDK runtime installed on the system, drawn behind the browser
// UI. Chromium paints over it with GetWinUIBackdropTint().
class WinUIBackdrop {
 public:
  // Returns null when the Windows App SDK runtime is missing or anything
  // fails, so the caller can fall back to the DWM material.
  static std::unique_ptr<WinUIBackdrop> Create(HWND hwnd, bool dark);

  WinUIBackdrop(const WinUIBackdrop&) = delete;
  WinUIBackdrop& operator=(const WinUIBackdrop&) = delete;
  virtual ~WinUIBackdrop() = default;

  // Whether this is the dark material. The controller ignores theme changes
  // once it draws, so a theme change needs a new backdrop.
  virtual bool IsDark() const = 0;

 protected:
  WinUIBackdrop() = default;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_WINUI_BACKDROP_WIN_H_
