// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_HEADER_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_HEADER_VIEW_H_

#include <memory>
#include <optional>

#include "base/memory/raw_ptr.h"
#include "base/callback_list.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "components/favicon/core/favicon_driver.h"
#include "components/favicon/core/favicon_driver_observer.h"
#include "content/public/browser/web_contents_observer.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/view.h"

class TabStripModel;

namespace ui {
class ColorProvider;
}

namespace gfx {
class Canvas;
}

namespace views {
class Button;
class ImageButton;
class ImageView;
class Label;
}  // namespace views

namespace rime {

class SplitPaneMenu;

// The color of a split page's header: the page's own color, as the toolbar
// takes the color of the page that has focus.
SkColor GetSplitPaneHeaderColor(content::WebContents* contents,
                                const ui::ColorProvider* color_provider);

// The header of the split page that doesn't have focus, as in Dia: the page
// that has focus has the toolbar at its top instead. It shows a grip, the
// page's icon and title, and a close button that closes the page's tab. It
// takes the page's own color, so it reads as the top of the page's card. A
// click anywhere else on it moves the focus to the page, and the toolbar with
// it. The grip drags the page; see SplitPaneDrag.
//
// With rime.split_confirm_close on, the close button asks first, as in Dia:
// the first click widens it into a red "Close?" pill, a second click closes,
// and moving the pointer off it or waiting a few seconds puts it back. A
// right-click on the header shows the split menu for the page, whose
// "Separate views" pulls it out into a tab of its own.
class SplitPaneHeaderView : public views::View,
                            public views::ContextMenuController,
                            public gfx::AnimationDelegate,
                            public content::WebContentsObserver,
                            public favicon::FaviconDriverObserver {
  METADATA_HEADER(SplitPaneHeaderView, views::View)

 public:
  explicit SplitPaneHeaderView(TabStripModel* tab_strip_model);
  SplitPaneHeaderView(const SplitPaneHeaderView&) = delete;
  SplitPaneHeaderView& operator=(const SplitPaneHeaderView&) = delete;
  ~SplitPaneHeaderView() override;

  // The page the header is for.
  void SetContents(content::WebContents* contents);

  // Room left clear at the trailing end, for the window's caption buttons.
  void SetTrailingReserve(int reserve);

  // Whether the page is a glass new tab page, whose card the split tray
  // darkens: the header then has no color of its own over it.
  void SetGlass(bool glass);

  // The color of the header's icons and text, which reads on the page's color.
  SkColor GetForegroundColor() const;

  // Paints the close button's background: the hover square, or the "Close?"
  // pill while the button asks to confirm.
  void PaintCloseButtonBackground(gfx::Canvas* canvas,
                                  const views::Button& button) const;

  // views::View:
  void Layout(PassKey) override;
  void OnPaint(gfx::Canvas* canvas) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  bool OnMouseDragged(const ui::MouseEvent& event) override;
  void OnMouseReleased(const ui::MouseEvent& event) override;
  void OnMouseCaptureLost() override;
  void OnMouseMoved(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;
  ui::Cursor GetCursor(const ui::MouseEvent& event) override;
  void OnThemeChanged() override;
  void VisibilityChanged(views::View* starting_from, bool is_visible) override;
  void RemovedFromWidget() override;

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

  // content::WebContentsObserver:
  void TitleWasSet(content::NavigationEntry* entry) override;
  void PrimaryPageChanged(content::Page& page) override;
  void DidStopLoading() override;
  void DidChangeThemeColor() override;
  void OnBackgroundColorChanged() override;
  void WebContentsDestroyed() override;

  // favicon::FaviconDriverObserver:
  void OnFaviconUpdated(favicon::FaviconDriver* favicon_driver,
                        NotificationIconType notification_icon_type,
                        const GURL& icon_url,
                        bool icon_url_changed,
                        const gfx::Image& image) override;

 private:
  void Update();
  // Gives the caption buttons the header's foreground while they sit over it.
  void UpdateCaptionColor();
  SkColor GetHeaderColor() const;
  void Activate();
  gfx::PointF GetGripCenter() const;
  bool IsOnGrip(const gfx::Point& point) const;
  void SetGripHovered(bool hovered);
  void CloseTab();
  // The close button's press: closes, or asks first.
  void OnClosePressed();
  bool ShouldConfirmClose() const;
  // Turns the close button into the "Close?" pill, or back.
  void SetConfirmingClose(bool confirming);
  void OnCloseButtonStateChanged();
  SkColor GetConfirmColor() const;
  // The width of the "Close?" pill, with its label and the close icon.
  int GetConfirmWidth() const;

  const raw_ptr<TabStripModel> tab_strip_model_;
  raw_ptr<views::ImageView> favicon_ = nullptr;
  raw_ptr<views::Label> title_ = nullptr;
  raw_ptr<views::ImageButton> close_button_ = nullptr;
  int trailing_reserve_ = 0;
  bool glass_ = false;
  bool grip_hovered_ = false;
  bool grip_pressed_ = false;
  // Whether the close button is the "Close?" pill, waiting for a second
  // click.
  bool confirming_close_ = false;
  gfx::SlideAnimation confirm_animation_{this};
  base::OneShotTimer confirm_timer_;
  base::CallbackListSubscription close_state_subscription_;
  std::unique_ptr<SplitPaneMenu> menu_;
  base::ScopedObservation<favicon::FaviconDriver,
                          favicon::FaviconDriverObserver>
      favicon_observation_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_HEADER_VIEW_H_
