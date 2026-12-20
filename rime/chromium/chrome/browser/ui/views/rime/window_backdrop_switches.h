// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_SWITCHES_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_SWITCHES_H_

namespace rime {

// Picks the Windows 11 system material behind browser windows when the
// "native frame materials" appearance setting is on.
inline constexpr char kWindowBackdropSwitch[] = "window-backdrop";
inline constexpr char kWindowBackdropAcrylic[] = "acrylic";
inline constexpr char kWindowBackdropMica[] = "mica";
inline constexpr char kWindowBackdropMicaAlt[] = "mica-alt";

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_WINDOW_BACKDROP_SWITCHES_H_
