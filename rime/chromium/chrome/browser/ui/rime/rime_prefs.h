// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_RIME_PREFS_H_
#define CHROME_BROWSER_UI_RIME_RIME_PREFS_H_

namespace rime::prefs {

// Whether links from other apps open in a Little Rime window instead of a tab.
// On by default.
inline constexpr char kLittleRimeEnabled[] = "rime.little_rime_enabled";

// Whether links can open in Peek, a preview over the current page: links
// clicked with kPeekTrigger's modifier, and links to other sites clicked in a
// pinned tab. On by default.
inline constexpr char kPeekEnabled[] = "rime.peek_enabled";

// Which modifier opens a clicked link in Peek, a PeekTrigger. As in Zen's
// Glance, Alt by default.
inline constexpr char kPeekTrigger[] = "rime.peek_trigger";

// Values of kPeekTrigger. Stored in prefs: don't renumber.
enum class PeekTrigger {
  kAlt = 0,
  kCtrl = 1,
  kShift = 2,
  kMaxValue = kShift,
};

}  // namespace rime::prefs

#endif  // CHROME_BROWSER_UI_RIME_RIME_PREFS_H_
