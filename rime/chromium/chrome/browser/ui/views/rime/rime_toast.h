// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_RIME_TOAST_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_RIME_TOAST_H_

#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"

class BrowserWindowInterface;

namespace gfx {
struct VectorIcon;
}

namespace rime {

// A short confirmation shown over the bottom of the page panel, in Rime's
// style: an acrylic pill with a lit top edge, a small outline icon that draws
// itself in, a line of text and an optional action button such as Undo.
struct ToastSpec {
  ToastSpec();
  ToastSpec(ToastSpec&&);
  ToastSpec& operator=(ToastSpec&&);
  ~ToastSpec();

  // A Lunicons outline icon, or null for none.
  raw_ptr<const gfx::VectorIcon> icon = nullptr;
  std::u16string text;
  // When non-empty, a button with this label runs `action` and closes the
  // toast. Toasts with an action show even when rime.toasts_enabled is off.
  std::u16string action_label;
  base::OnceClosure action;
  // For a number that changes in steps, such as the zoom level: when an
  // odometer toast is showing, a new one updates it in place, and the
  // number's digits roll to their new values, as in Dia's zoom toast. Text
  // before and after the number stays put. No action button.
  bool odometer = false;
};

// Shows `spec` in `browser`'s window, replacing any toast already showing,
// or updating it when both are odometer toasts. Does nothing for toasts
// without an action when rime.toasts_enabled is off.
void ShowToast(BrowserWindowInterface* browser, ToastSpec spec);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_RIME_TOAST_H_
