// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PEEK_CONTROLLER_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PEEK_CONTROLLER_H_

#include <memory>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/ui/rime/peek.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents_delegate.h"
#include "ui/views/controls/webview/unhandled_keyboard_event_handler.h"
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget_observer.h"

class BrowserView;

namespace views {
class WebView;
}

namespace rime {

class PeekOverlay;

// Shows Peek in a browser window: a card with the link's page over the
// active tab's page, which is dimmed behind it. The card's page has its own
// WebContents, which this owns until it is closed or opened as a tab.
class PeekController : public Peek,
                       public content::WebContentsDelegate,
                       public views::ViewObserver,
                       public views::WidgetObserver {
 public:
  explicit PeekController(BrowserView* browser_view);
  PeekController(const PeekController&) = delete;
  PeekController& operator=(const PeekController&) = delete;
  ~PeekController() override;

  bool is_open() const { return overlay_ != nullptr; }

  base::WeakPtr<PeekController> GetWeakPtr();

  // Closes Peek and destroys its page. With `focus_page`, focus goes back to
  // the tab's page if it was in Peek.
  void Close(bool focus_page);

  // Moves Peek's page into a tab after the active tab, and activates it.
  void OpenAsTab();

  // Moves Peek's page into a tab beside the active tab, in a split view with
  // it, as Glance's split button does in Zen. If the active tab is already in
  // a split view, the page opens as a tab instead.
  void OpenInSplit();

  // Closes Peek once the current event is handled, for events from its own
  // views.
  void CloseSoon();

  // Peek:
  bool CanOpen() const override;
  bool Open(content::WebContents* source,
            const content::OpenURLParams& params) override;

  // content::WebContentsDelegate:
  content::WebContents* OpenURLFromTab(
      content::WebContents* source,
      const content::OpenURLParams& params,
      base::OnceCallback<void(content::NavigationHandle&)>
          navigation_handle_callback) override;
  content::WebContents* AddNewContents(
      content::WebContents* source,
      std::unique_ptr<content::WebContents> new_contents,
      const GURL& target_url,
      WindowOpenDisposition disposition,
      const blink::mojom::WindowFeatures& window_features,
      bool user_gesture,
      bool* was_blocked) override;
  void CloseContents(content::WebContents* source) override;
  bool HandleContextMenu(content::RenderFrameHost& render_frame_host,
                         const content::ContextMenuParams& params) override;
  content::KeyboardEventProcessingResult PreHandleKeyboardEvent(
      content::WebContents* source,
      const input::NativeWebKeyboardEvent& event) override;
  bool HandleKeyboardEvent(content::WebContents* source,
                           const input::NativeWebKeyboardEvent& event) override;

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override;

  // views::WidgetObserver:
  void OnWidgetDestroying(views::Widget* widget) override;

 private:
  // Called when the tab below Peek stops being the active tab or leaves the
  // window.
  void OnTabWillDeactivate(tabs::TabInterface* tab);
  void OnTabWillDetach(tabs::TabInterface* tab,
                       tabs::TabInterface::DetachReason reason);

  // Takes the page out of Peek and removes the overlay. Focus stays where it
  // is.
  std::unique_ptr<content::WebContents> TakeContents();

  void UpdateBounds();

  const raw_ptr<BrowserView> browser_view_;
  std::unique_ptr<content::WebContents> contents_;
  raw_ptr<PeekOverlay> overlay_ = nullptr;
  std::vector<base::CallbackListSubscription> tab_subscriptions_;
  views::UnhandledKeyboardEventHandler unhandled_keyboard_event_handler_;

  base::ScopedObservation<views::View, views::ViewObserver>
      contents_observation_{this};
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
  base::WeakPtrFactory<PeekController> weak_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PEEK_CONTROLLER_H_
