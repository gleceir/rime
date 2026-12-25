// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_TAB_RENAME_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_TAB_RENAME_H_

#include <memory>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_tracker.h"
#include "ui/views/widget/widget.h"

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace ui {
class KeyEvent;
class MouseEvent;
}  // namespace ui

namespace views {
class BubbleDialogDelegate;
class Label;
class View;
}  // namespace views

namespace rime {

class TabRenameField;

// Renames a tab from its view in the sidebar or the horizontal tab row.
// Double-clicking the title, pressing F2 while the tab has focus, or "Rename
// tab..." in its menu opens a text field over the title. Enter or clicking
// away keeps the name, Escape cancels, and an empty name goes back to the page
// title. Pinned tiles show no title, so they get the field in a small bubble
// instead. One is owned by each tab view.
class TabRenameHelper : public views::ViewObserver {
 public:
  using TabGetter = base::RepeatingCallback<tabs::TabInterface*()>;

  // `host` is the tab view and `title` its title label, a child of `host`.
  TabRenameHelper(views::View* host, views::Label* title, TabGetter get_tab);
  TabRenameHelper(const TabRenameHelper&) = delete;
  TabRenameHelper& operator=(const TabRenameHelper&) = delete;
  ~TabRenameHelper() override;

  // Call from the host's OnMousePressed and OnKeyPressed before handling the
  // event. They return true if they started renaming, and the host should then
  // consume the event.
  bool HandleMousePressed(const ui::MouseEvent& event);
  bool HandleKeyPressed(const ui::KeyEvent& event);

  // Opens the field, inline over the title when it's shown, or in a bubble.
  void StartRename();

  bool IsRenaming() const;

 private:
  void OnRenameRequested(tabs::TabInterface* tab);
  bool CanRenameInline() const;
  void StartInlineRename(tabs::TabInterface* tab);
  void StartBubbleRename(tabs::TabInterface* tab);
  void UpdateInlineFieldBounds();
  void OnInlineFieldFinished(bool restore_focus);
  void OnBubbleClosed(views::Widget::ClosedReason reason);
  void CloseBubble();

  // views::ViewObserver, for the title:
  void OnViewBoundsChanged(views::View* observed_view) override;
  void OnViewVisibilityChanged(views::View* observed_view,
                               views::View* starting_view,
                               bool visible) override;

  const raw_ptr<views::View> host_;
  const raw_ptr<views::Label> title_;
  const TabGetter get_tab_;

  // The inline field, a child of `host_`.
  views::ViewTracker inline_field_;

  // The bubble for pinned tiles, and its field.
  std::unique_ptr<views::BubbleDialogDelegate> bubble_delegate_;
  std::unique_ptr<views::Widget> bubble_widget_;
  raw_ptr<TabRenameField> bubble_field_ = nullptr;

  base::ScopedObservation<views::View, views::ViewObserver> title_observation_{
      this};
  base::CallbackListSubscription rename_requested_subscription_;
  base::WeakPtrFactory<TabRenameHelper> weak_ptr_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_TAB_RENAME_H_
