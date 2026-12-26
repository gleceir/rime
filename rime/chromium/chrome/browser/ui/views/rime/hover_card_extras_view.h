// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_EXTRAS_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_EXTRAS_VIEW_H_

#include <array>
#include <memory>
#include <optional>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view.h"

class BrowserWindowInterface;
class HoverCardAnchorTarget;
class TabStripRegionView;

namespace views {
class BubbleDialogDelegate;
class Label;
class Widget;
}  // namespace views

namespace rime {

class HoverCardActionButton;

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

// Lets the hover card in `widget` take clicks on its buttons. Hover cards
// can't be activated, and Windows drops clicks on such a window unless it's
// marked (ui::kRimeClickWithoutActivation).
void AllowHoverCardClicks(views::Widget* widget);

// Sets up `row`, a hover card's row for its `title` label, to hold the
// action buttons at its end, and returns the space they go in. The title
// takes what's left and wraps to two lines; the buttons sit centered on its
// first line, in the card's top right corner.
views::View* SetUpHoverCardTitleRow(views::View* row, views::View* title);

// The margins of a card's title row, in place of Chromium's 12 DIP margins
// around the title: the buttons' 24 DIP squares reach into them, so the text
// keeps its place and the icons end 12 DIPs from the card's edge.
gfx::Insets GetHoverCardTitleRowMargins(bool has_domain);

// Rime's hover card, which shows no page preview. With kHoverCardActions on,
// icon buttons for Pin or Unpin, Bookmark, and Split with the current tab
// sit at the end of the title's row, with the domain below, after Mute site
// or Unmute site while the tab is playing sound or muted.
// - For a single tab, the buttons go in Chromium's own card, in the title
//   row's slot (SetUpHoverCardTitleRow()).
// - For a tab in a split, this view shows both halves in place of the card's
//   own contents, each a title row and a domain, with the buttons on the
//   title row of the half the card is for.
class HoverCardExtrasView : public views::View {
  METADATA_HEADER(HoverCardExtrasView, views::View)

 public:
  using FindTabCallback = base::RepeatingCallback<tabs::TabInterface*(
      const HoverCardAnchorTarget*)>;

  // `find_tab` maps the card's target to its tab. `dismiss` closes the card.
  // `tab_card_slot` is the slot in Chromium's card's domain row, where the
  // buttons go for a single tab; null without buttons.
  HoverCardExtrasView(FindTabCallback find_tab,
                      base::RepeatingClosure dismiss,
                      bool actions_enabled,
                      views::View* tab_card_slot);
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
    raw_ptr<views::View> slot = nullptr;
  };

  // Shows the split panel for `tab` if it's in a split. Returns the index of
  // its half, or nullopt.
  std::optional<size_t> UpdateSplit(tabs::TabInterface* tab);
  void UpdateActions(tabs::TabInterface* tab);
  // Moves the buttons into `slot`.
  void PlaceActions(views::View* slot);

  void ToggleSiteMuted();
  void TogglePinned();
  void ToggleBookmark();
  void SplitWithActive();

  const FindTabCallback find_tab_;
  const base::RepeatingClosure dismiss_;
  const bool actions_enabled_;
  const raw_ptr<views::View> tab_card_slot_;

  tabs::TabHandle tab_;

  raw_ptr<views::View> split_panel_ = nullptr;
  std::array<Half, 2> halves_;

  raw_ptr<views::View> actions_ = nullptr;
  raw_ptr<HoverCardActionButton> mute_button_ = nullptr;
  raw_ptr<HoverCardActionButton> pin_button_ = nullptr;
  raw_ptr<HoverCardActionButton> bookmark_button_ = nullptr;
  raw_ptr<HoverCardActionButton> split_button_ = nullptr;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_EXTRAS_VIEW_H_
