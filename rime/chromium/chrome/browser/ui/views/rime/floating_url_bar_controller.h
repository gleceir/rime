// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_CONTROLLER_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_CONTROLLER_H_

#include <cstddef>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/ui/rime/floating_url_bar.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget_observer.h"

class BrowserView;
class LocationBarView;

namespace views {
class View;
}

namespace rime {

class FloatingUrlBarHost;

// Floats the location bar over the page, like Zen's URL bar. It moves the
// toolbar's LocationBarView into a card above the contents and back again, so
// the omnibox and everything in it keep working as they are; a placeholder
// keeps the toolbar's layout still while the bar is away.
class FloatingUrlBarController : public FloatingUrlBar,
                                 public views::FocusChangeListener,
                                 public views::ViewObserver,
                                 public views::WidgetObserver {
 public:
  explicit FloatingUrlBarController(BrowserView* browser_view);
  FloatingUrlBarController(const FloatingUrlBarController&) = delete;
  FloatingUrlBarController& operator=(const FloatingUrlBarController&) = delete;
  ~FloatingUrlBarController() override;

  bool is_floating() const { return placeholder_ != nullptr; }

  // Puts the location bar back in the toolbar. With `focus_page`, also moves
  // focus to the page.
  void Close(bool focus_page);

  // Places the floating card over the page.
  void UpdateBounds();

  // FloatingUrlBar:
  bool ShowForNewTab() override;
  bool ShowForFocus() override;
  bool IsOpeningNewTab() const override;

  // views::FocusChangeListener:
  void OnWillChangeFocus(views::View* focused_before,
                         views::View* focused_now) override {}
  void OnDidChangeFocus(views::View* focused_before,
                        views::View* focused_now) override;

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override;

  // views::WidgetObserver:
  void OnWidgetDestroying(views::Widget* widget) override;

 private:
  enum class Reason {
    kNewTab,
    kFocus,
  };

  UrlBarFloatMode GetMode() const;
  bool CanFloat() const;
  LocationBarView* GetLocationBar() const;

  // Moves the location bar into the floating card.
  void Float(Reason reason);
  void FloatFocusedLocationBar();
  void CloseIfFocusLeft();

  const raw_ptr<BrowserView> browser_view_;
  raw_ptr<FloatingUrlBarHost> host_ = nullptr;
  // Holds the location bar's place in the toolbar while it floats.
  raw_ptr<views::View> placeholder_ = nullptr;
  Reason reason_ = Reason::kFocus;
  // What was typed in a bar for a new tab that was closed without going
  // anywhere, as Zen keeps it.
  std::u16string new_tab_draft_;
  // Set while the location bar is moving, when focus changes are our own.
  bool moving_ = false;
  // Set once the window is going away, when nothing else needs to hear that
  // the bar closed.
  bool destroying_ = false;
  raw_ptr<views::FocusManager> focus_manager_ = nullptr;

  base::ScopedObservation<views::View, views::ViewObserver>
      contents_observation_{this};
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
  base::WeakPtrFactory<FloatingUrlBarController> weak_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_CONTROLLER_H_
