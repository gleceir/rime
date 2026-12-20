// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_WIN_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_WIN_H_

#include <windows.h>

#include "third_party/skia/include/core/SkColor.h"

namespace rime {

// Whether DWM can draw a system material behind the client area. That needs
// DWMWA_SYSTEMBACKDROP_TYPE, which arrived in Windows 11 22H2.
bool SupportsSystemBackdrop();

// Puts the material chosen with --window-backdrop (acrylic by default) behind
// |hwnd| when |enabled|, or else Chromium's own Mica placeholder, which only
// shows until the GPU process draws the window.
void SetSystemBackdrop(HWND hwnd, bool enabled);

// The color painted over the material, from the theme's frame color. Acrylic
// already blurs and tints, so it takes a lighter tint than Mica, which is
// nearly opaque.
SkColor GetBackdropTint(SkColor frame_color);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_WIN_H_
