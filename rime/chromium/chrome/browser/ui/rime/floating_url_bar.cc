// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/floating_url_bar.h"

#include <utility>

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"

namespace rime {

DEFINE_USER_DATA(FloatingUrlBar);

void RegisterFloatingUrlBarPrefs(PrefRegistrySimple* registry) {
  registry->RegisterIntegerPref(
      kUrlBarFloatModePref, std::to_underlying(UrlBarFloatMode::kWhenTyping));
  registry->RegisterBooleanPref(kFloatNewTabsInHorizontalLayoutPref, false);
  registry->RegisterBooleanPref(kFloatingBarShortcutsPref, true);
  registry->RegisterListPref(kFloatingBarShortcutSitesPref);
  registry->RegisterBooleanPref(kFloatingBarShortcutsMostVisitedPref, true);
}

UrlBarFloatMode GetUrlBarFloatMode(const PrefService* prefs) {
  const int value = prefs->GetInteger(kUrlBarFloatModePref);
  if (value < 0 || value > std::to_underlying(UrlBarFloatMode::kMaxValue)) {
    return UrlBarFloatMode::kWhenTyping;
  }
  return static_cast<UrlBarFloatMode>(value);
}

FloatingUrlBar::FloatingUrlBar(BrowserWindowInterface* browser)
    : scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {}

FloatingUrlBar::~FloatingUrlBar() = default;

base::CallbackListSubscription FloatingUrlBar::AddStateChangedCallback(
    base::RepeatingClosure callback) {
  return state_changed_callbacks_.Add(std::move(callback));
}

void FloatingUrlBar::NotifyStateChanged() {
  state_changed_callbacks_.Notify();
}

// static
FloatingUrlBar* FloatingUrlBar::From(BrowserWindowInterface* browser) {
  return browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
}

bool MaybeShowFloatingUrlBarForNewTab(BrowserWindowInterface* browser) {
  FloatingUrlBar* const bar = FloatingUrlBar::From(browser);
  return bar && bar->ShowForNewTab();
}

bool MaybeShowFloatingUrlBarForFocus(BrowserWindowInterface* browser) {
  FloatingUrlBar* const bar = FloatingUrlBar::From(browser);
  return bar && bar->ShowForFocus();
}

}  // namespace rime
