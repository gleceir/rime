// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_WIN_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_WIN_H_

#include <windows.h>

#include "third_party/skia/include/core/SkColor.h"

namespace rime {

// Whether Windows can draw a material behind the client area. DWM system
// backdrops arrived in Windows 11 22H2.
bool SupportsSystemBackdrop();

// Puts the material chosen with --window-backdrop behind |hwnd| when
// |enabled|. The default is Aside's WinUI acrylic, with DWM's acrylic as the
// fallback; otherwise Chromium's Mica placeholder is restored, which only
// shows until the GPU process draws the window.
void SetSystemBackdrop(HWND hwnd, bool enabled);

// Removes the material before |hwnd| goes away.
void ReleaseSystemBackdrop(HWND hwnd);

// Follows the browser theme: |frame_color| is the frame color the material
// stands in for. Cheap when nothing changed.
void UpdateSystemBackdropTheme(HWND hwnd, SkColor frame_color);

// The color Chromium paints over the material.
SkColor GetBackdropTint(HWND hwnd, SkColor frame_color);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_WIN_H_
