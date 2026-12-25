// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PINNED_RETURN_BUTTON_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PINNED_RETURN_BUTTON_H_

#include <memory>

#include "base/functional/callback.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/tabs/public/tab_interface.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/controls/button/button.h"

namespace rime {

// Back to pinned, as in Dia: once a pinned tab has left its pinned URL,
// hovering its favicon fades the favicon into a return arrow, and a click
// takes the tab back to its pinned URL, as the tab menu's "Return to pinned
// URL" does. With Ctrl held the arrow becomes "Move to a new tab", which moves
// the page, as it is, into a regular tab after the pinned tabs and resets the
// pin to its pinned URL.
//
// Lives in the tab's view over its favicon, which the tab view keeps it on
// with SetFaviconBounds(): TabView in the sidebar and Tab in the horizontal
// tab row. It's only there while the tab can return, and
// rime.pinned_return_button is on; at rest it draws nothing.
class PinnedReturnButton : public views::Button {
  METADATA_HEADER(PinnedReturnButton, views::Button)

 public:
  // `set_favicon_opacity` fades the tab's favicon as the arrow fades in.
  PinnedReturnButton(tabs::TabHandle tab,
                     base::RepeatingCallback<void(float)> set_favicon_opacity);
  PinnedReturnButton(const PinnedReturnButton&) = delete;
  PinnedReturnButton& operator=(const PinnedReturnButton&) = delete;
  ~PinnedReturnButton() override;

  // Where the favicon is drawn in the tab view, a 16 DIP square, or an empty
  // rect while the favicon is hidden, e.g. for an alert indicator.
  void SetFaviconBounds(const gfx::Rect& favicon_bounds);

  // The color of the tab's title, which the arrow is drawn in.
  void SetIconColor(SkColor color);

  // Shows or hides the button for the tab's current state. Called when the
  // tab's data changes, e.g. after a navigation.
  void Refresh();

  // views::Button:
  bool OnMousePressed(const ui::MouseEvent& event) override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseMoved(const ui::MouseEvent& event) override;
  void StateChanged(ButtonState old_state) override;
  void PaintButtonContents(gfx::Canvas* canvas) override;
  void AnimationProgressed(const gfx::Animation* animation) override;
  void RemovedFromWidget() override;

 private:
  class ModifierWatcher;

  bool ShouldShow() const;
  bool CanSeparate() const;
  void SetCtrlDown(bool ctrl_down);
  void UpdateTooltip();
  void OnPressed(const ui::Event& event);

  const tabs::TabHandle tab_handle_;
  base::RepeatingCallback<void(float)> set_favicon_opacity_;
  PrefChangeRegistrar pref_change_registrar_;

  bool has_favicon_ = false;
  bool ctrl_down_ = false;
  SkColor icon_color_ = SK_ColorWHITE;

  // Fades the arrow in over the favicon while hovered.
  gfx::SlideAnimation fade_{this};

  // Watches Ctrl while hovered, wherever keyboard focus is.
  std::unique_ptr<ModifierWatcher> modifier_watcher_;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PINNED_RETURN_BUTTON_H_
