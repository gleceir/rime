// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_EXTRAS_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_EXTRAS_VIEW_H_

#include <array>
#include <memory>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view.h"

class BrowserWindowInterface;
class HoverCardAnchorTarget;
class TabHoverCardThumbnailObserver;
class TabStripRegionView;

namespace gfx {
class ImageSkia;
}

namespace views {
class BubbleDialogDelegate;
class Label;
}  // namespace views

namespace rime {

class HoverCardActionButton;
class HoverCardSplitThumbnail;

// The tab `target` stands for in `tab_strip`, or null for a group header.
tabs::TabInterface* FindTabForHoverCardTarget(
    TabStripRegionView* tab_strip,
    BrowserWindowInterface* browser,
    const HoverCardAnchorTarget* target);

// Whether hover cards in `browser` carry action buttons
// (rime::prefs::kHoverCardActions).
bool AreHoverCardActionsEnabled(BrowserWindowInterface* browser);

// Where a hover card may go: the part of the display's work area that the
// browser window covers, so cards never spill over other apps. Used as the
// card's available screen bounds callback.
gfx::Rect GetHoverCardAvailableBounds(views::BubbleDialogDelegate* bubble,
                                      const gfx::Rect& anchor_rect);

// Rime's additions to a tab hover card, below Chromium's contents:
// - for a tab in a split, both halves: each one's title and domain, and their
//   previews side by side, in place of the card's own single-tab contents;
// - with kHoverCardActions on, a row of icon buttons: Pin or Unpin, Bookmark,
//   and Split with the current tab.
class HoverCardExtrasView : public views::View {
  METADATA_HEADER(HoverCardExtrasView, views::View)

 public:
  using FindTabCallback = base::RepeatingCallback<tabs::TabInterface*(
      const HoverCardAnchorTarget*)>;

  // `find_tab` maps the card's target to its tab. `dismiss` closes the card.
  HoverCardExtrasView(FindTabCallback find_tab,
                      base::RepeatingClosure dismiss,
                      bool actions_enabled,
                      bool show_images);
  HoverCardExtrasView(const HoverCardExtrasView&) = delete;
  HoverCardExtrasView& operator=(const HoverCardExtrasView&) = delete;
  ~HoverCardExtrasView() override;

  // Shows what fits `target`. Returns true when the split panel replaces the
  // card's own tab contents.
  bool Update(const HoverCardAnchorTarget* target);

  // Whether the card has buttons, and so takes clicks.
  bool actions_enabled() const { return actions_enabled_; }

 private:
  struct Half {
    raw_ptr<views::Label> title = nullptr;
    raw_ptr<views::Label> domain = nullptr;
    raw_ptr<HoverCardSplitThumbnail> thumbnail = nullptr;
    std::unique_ptr<TabHoverCardThumbnailObserver> observer;
    base::CallbackListSubscription subscription;
  };

  void UpdateSplit(tabs::TabInterface* tab);
  void UpdateActions(tabs::TabInterface* tab);
  void OnThumbnail(size_t half, gfx::ImageSkia image);

  void TogglePinned();
  void ToggleBookmark();
  void SplitWithActive();

  const FindTabCallback find_tab_;
  const base::RepeatingClosure dismiss_;
  const bool actions_enabled_;
  const bool show_images_;

  tabs::TabHandle tab_;

  raw_ptr<views::View> split_panel_ = nullptr;
  raw_ptr<views::View> thumbnails_ = nullptr;
  std::array<Half, 2> halves_;

  raw_ptr<views::View> actions_ = nullptr;
  raw_ptr<HoverCardActionButton> pin_button_ = nullptr;
  raw_ptr<HoverCardActionButton> bookmark_button_ = nullptr;
  raw_ptr<HoverCardActionButton> split_button_ = nullptr;

  base::WeakPtrFactory<HoverCardExtrasView> weak_ptr_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_EXTRAS_VIEW_H_
