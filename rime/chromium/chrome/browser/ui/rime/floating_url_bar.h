// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_FLOATING_URL_BAR_H_
#define CHROME_BROWSER_UI_RIME_FLOATING_URL_BAR_H_

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class PrefRegistrySimple;
class PrefService;

namespace rime {

// When the URL bar floats over the page, like Zen's. Stored in the
// rime.urlbar.float_mode pref.
enum class UrlBarFloatMode {
  // Floats when opened with the New Tab button, Ctrl+T or Ctrl+L, but stays in
  // the toolbar when clicked.
  kWhenTyping = 0,
  // Also floats when clicked, and for new tabs in the horizontal layout.
  kAlways = 1,
  // Never floats.
  kNormal = 2,
  kMaxValue = kNormal,
};

inline constexpr char kUrlBarFloatModePref[] = "rime.urlbar.float_mode";

// Whether the New Tab button and Ctrl+T open the floating bar in the
// horizontal layout too, instead of the new tab page. The vertical layout
// always floats it for new tabs.
inline constexpr char kFloatNewTabsInHorizontalLayoutPref[] =
    "rime.urlbar.float_new_tabs_horizontal";

// Whether the floating bar shows a row of the most visited sites when it opens
// for a new tab (FloatingUrlBarShortcuts).
inline constexpr char kFloatingBarShortcutsPref[] = "rime.urlbar.shortcuts";
// The user's own shortcuts, in order: a list of {"url", "title"}.
inline constexpr char kFloatingBarShortcutSitesPref[] =
    "rime.urlbar.shortcut_sites";
// Whether the most visited sites fill the rest of the row.
inline constexpr char kFloatingBarShortcutsMostVisitedPref[] =
    "rime.urlbar.shortcuts_most_visited";

void RegisterFloatingUrlBarPrefs(PrefRegistrySimple* registry);
UrlBarFloatMode GetUrlBarFloatMode(const PrefService* prefs);

// The browser window's floating URL bar, for code outside of views.
class FloatingUrlBar {
 public:
  DECLARE_USER_DATA(FloatingUrlBar);

  FloatingUrlBar(const FloatingUrlBar&) = delete;
  FloatingUrlBar& operator=(const FloatingUrlBar&) = delete;

  static FloatingUrlBar* From(BrowserWindowInterface* browser);

  // Opens the bar for the New Tab button or Ctrl+T, so that a tab is only
  // opened when the user picks somewhere to go. Returns false when the
  // caller should open a new tab itself: when the bar can't float, or in the
  // horizontal layout unless the mode is kAlways or
  // kFloatNewTabsInHorizontalLayoutPref is set.
  virtual bool ShowForNewTab() = 0;

  // Opens the bar for Ctrl+L. Returns false when the caller should focus the
  // location bar in the toolbar itself.
  virtual bool ShowForFocus() = 0;

  // Whether the bar was opened for a new tab, so accepting it opens one.
  virtual bool IsOpeningNewTab() const = 0;

  // Runs `callback` whenever the bar opens or closes.
  base::CallbackListSubscription AddStateChangedCallback(
      base::RepeatingClosure callback);

 protected:
  explicit FloatingUrlBar(BrowserWindowInterface* browser);
  virtual ~FloatingUrlBar();

  void NotifyStateChanged();

 private:
  base::RepeatingClosureList state_changed_callbacks_;
  ui::ScopedUnownedUserData<FloatingUrlBar> scoped_unowned_user_data_;
};

// Shows the floating bar for a new tab if there is one. Returns false when the
// caller should open a new tab itself.
bool MaybeShowFloatingUrlBarForNewTab(BrowserWindowInterface* browser);

// The same for focusing the location bar with Ctrl+L.
bool MaybeShowFloatingUrlBarForFocus(BrowserWindowInterface* browser);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_FLOATING_URL_BAR_H_
