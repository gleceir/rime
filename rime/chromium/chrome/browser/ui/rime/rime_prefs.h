// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_RIME_PREFS_H_
#define CHROME_BROWSER_UI_RIME_RIME_PREFS_H_

namespace rime::prefs {

// Whether links from other apps open in a Little Rime window instead of a tab.
// On by default.
inline constexpr char kLittleRimeEnabled[] = "rime.little_rime_enabled";

// Whether shift-clicking a link opens it in Peek. On by default.
inline constexpr char kPeekEnabled[] = "rime.peek_enabled";

}  // namespace rime::prefs

#endif  // CHROME_BROWSER_UI_RIME_RIME_PREFS_H_
