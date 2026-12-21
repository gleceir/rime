// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIME_ADAPTIVE_DARK_MODE_PREFS_H_
#define CHROME_BROWSER_RIME_ADAPTIVE_DARK_MODE_PREFS_H_

namespace rime::prefs {

// Rime: adaptive dark mode for web content. Off by default.
inline constexpr char kAdaptiveDarkModeEnabled[] =
    "rime.adaptive_dark_mode.enabled";

// When adaptive dark mode applies; one of AdaptiveDarkModeWhen.
inline constexpr char kAdaptiveDarkModeWhen[] = "rime.adaptive_dark_mode.when";

// Values of kAdaptiveDarkModeWhen. Must match appearance_page.ts.
enum class AdaptiveDarkModeWhen : int {
  // Only while the browser or system theme is dark.
  kFollowSystem = 0,
  kAlways = 1,
};

}  // namespace rime::prefs

#endif  // CHROME_BROWSER_RIME_ADAPTIVE_DARK_MODE_PREFS_H_
