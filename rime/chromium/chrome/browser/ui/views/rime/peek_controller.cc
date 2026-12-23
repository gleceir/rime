// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/peek_controller.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "brave/browser/containers/containers_navigator_utils.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_contents/tab_util.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/multi_contents_view.h"
#include "chrome/browser/ui/views/rime/aside_metrics.h"
#include "chrome/browser/ui/views/rime/split_view_style.h"
#include "chrome/grit/generated_resources.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/frame_tree_node_id.h"
#include "content/public/browser/keyboard_event_processing_result.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/blink/public/mojom/window_features/window_features.mojom.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/window_open_disposition.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/strings/grit/ui_strings.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/native/native_view_host.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace rime {
namespace {

// The dimmed page behind the card.
constexpr SkColor kBackdropColor = SkColorSetA(SK_ColorBLACK, 0x59);

// The card covers most of the page, as in Arc and Zen.
constexpr int kCardWidthPercent = 85;
constexpr int kCardHeightPercent = 90;
constexpr int kMaxCardWidth = 1100;

// The round buttons in a column beside the card's top right corner.
constexpr int kButtonSize = 28;
constexpr int kButtonIconSize = 16;
constexpr int kButtonGap = 6;
// Room on each side of the card, enough for the buttons, so the card stays
// centered.
constexpr int kMinSideMargin = kButtonSize + 2 * kButtonGap;
constexpr int kMinTopMargin = 16;

// The page behind the card is blurred a little as well as dimmed, to set the
// card apart from it.
constexpr float kBackdropBlurSigma = 6.0f;

constexpr int kShadowElevation = 16;

gfx::ShadowValues GetCardShadows() {
  return gfx::ShadowValue::MakeShadowValues(
      kShadowElevation, SkColorSetA(SK_ColorBLACK, 0x3D),
      SkColorSetA(SK_ColorBLACK, 0x29));
}

// The buttons' chips. Over the dimmed page, a dark theme's background color is
// nearly the page's own, so on dark the chips are a step brighter than what
// is behind them, as the sidebar's chips are on the acrylic.
class PeekButtonBackground : public views::Background {
 public:
  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    const SkColor color =
        view->GetColorProvider()->GetColor(ui::kColorPrimaryBackground);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(color_utils::IsDark(color)
                       ? SkColorSetA(SK_ColorWHITE, 0x2E)
                       : color);
    canvas->DrawRoundRect(gfx::RectF(view->GetLocalBounds()),
                          kButtonSize / 2.0f, flags);
  }
};

std::unique_ptr<views::ImageButton> CreatePeekButton(
    base::RepeatingClosure callback,
    const gfx::VectorIcon& icon,
    int tooltip_id) {
  std::unique_ptr<views::ImageButton> button =
      views::CreateVectorImageButtonWithNativeTheme(std::move(callback), icon,
                                                    kButtonIconSize);
  button->SetPreferredSize(gfx::Size(kButtonSize, kButtonSize));
  button->SetBackground(std::make_unique<PeekButtonBackground>());
  views::InstallCircleHighlightPathGenerator(button.get());
  const std::u16string label = l10n_util::GetStringUTF16(tooltip_id);
  button->SetTooltipText(label);
  button->GetViewAccessibility().SetName(label);
  return button;
}

}  // namespace

// Covers the page area of the window: the dimmed page, the card with Peek's
// page, and its buttons. Clicking the dimmed page closes Peek.
class PeekOverlay : public views::View {
  METADATA_HEADER(PeekOverlay, views::View)

 public:
  PeekOverlay(PeekController* controller, content::WebContents* contents)
      : controller_(controller) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetBackgroundBlur(kBackdropBlurSigma);

    web_view_ = AddChildView(
        std::make_unique<views::WebView>(contents->GetBrowserContext()));
    web_view_->SetWebContents(contents);

    open_as_tab_button_ = AddChildView(CreatePeekButton(
        base::BindRepeating(&PeekOverlay::OnOpenAsTabPressed,
                            base::Unretained(this)),
        kOpenInNewIcon, IDS_RIME_OPEN_AS_TAB));
    close_button_ = AddChildView(CreatePeekButton(
        base::BindRepeating(&PeekOverlay::OnClosePressed,
                            base::Unretained(this)),
        vector_icons::kCloseIcon, IDS_APP_CLOSE));
    split_button_ = AddChildView(CreatePeekButton(
        base::BindRepeating(&PeekOverlay::OnSplitPressed,
                            base::Unretained(this)),
        kSplitSceneIcon, IDS_RIME_PEEK_SPLIT));
    // As in Zen: Close, then Expand (Open as Tab), then Split.
    ReorderChildView(close_button_, 1);

    // Escape closes Peek when its buttons have focus. The page's own Escape
    // goes through PeekController::PreHandleKeyboardEvent().
    AddAccelerator(ui::Accelerator(ui::VKEY_ESCAPE, ui::EF_NONE));
  }
  PeekOverlay(const PeekOverlay&) = delete;
  PeekOverlay& operator=(const PeekOverlay&) = delete;
  ~PeekOverlay() override = default;

  views::WebView* web_view() { return web_view_; }

  void SetCornerRadii(const gfx::RoundedCornersF& radii) {
    if (layer()->rounded_corner_radii() == radii) {
      return;
    }
    layer()->SetRoundedCornerRadius(radii);
    layer()->SetIsFastRoundedCorner(true);
  }

  gfx::Rect GetCardBounds() const {
    const gfx::Rect area = GetLocalBounds();
    const int width = std::max(
        0, std::min({area.width() * kCardWidthPercent / 100, kMaxCardWidth,
                     area.width() - 2 * kMinSideMargin}));
    const int height =
        std::max(0, std::min(area.height() * kCardHeightPercent / 100,
                             area.height() - 2 * kMinTopMargin));
    return gfx::Rect(area.x() + (area.width() - width) / 2,
                     area.y() + (area.height() - height) / 2, width, height);
  }

  // views::View:
  void Layout(PassKey) override {
    const gfx::Rect card = GetCardBounds();
    web_view_->SetBoundsRect(card);
    const gfx::RoundedCornersF radii(kPagePanelCornerRadius);
    if (web_view_->holder()->GetNativeViewCornerRadii() != radii) {
      web_view_->holder()->SetNativeViewCornerRadii(radii);
    }

    // The buttons sit in a column beside the card's top right corner, Close
    // first.
    const int x = card.right() + kButtonGap;
    int y = card.y();
    close_button_->SetBoundsRect(
        GetMirroredRect(gfx::Rect(x, y, kButtonSize, kButtonSize)));
    y += kButtonSize + kButtonGap;
    open_as_tab_button_->SetBoundsRect(
        GetMirroredRect(gfx::Rect(x, y, kButtonSize, kButtonSize)));
    y += kButtonSize + kButtonGap;
    split_button_->SetBoundsRect(
        GetMirroredRect(gfx::Rect(x, y, kButtonSize, kButtonSize)));
  }

  void OnPaint(gfx::Canvas* canvas) override {
    canvas->DrawColor(kBackdropColor);

    const ui::ColorProvider* const color_provider = GetColorProvider();
    if (!color_provider) {
      return;
    }
    const gfx::RectF inner(GetCardBounds());
    gfx::RectF outer = inner;
    outer.Outset(kPagePanelBorderThickness);
    const SkRRect inner_rrect =
        SkRRect::MakeRectXY(gfx::RectFToSkRect(inner), kPagePanelCornerRadius,
                            kPagePanelCornerRadius);
    const SkRRect outer_rrect = SkRRect::MakeRectXY(
        gfx::RectFToSkRect(outer),
        kPagePanelCornerRadius + kPagePanelBorderThickness,
        kPagePanelCornerRadius + kPagePanelBorderThickness);

    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kFill_Style);

    // The card, with its shadow, under the page while it loads.
    flags.setColor(color_provider->GetColor(ui::kColorPrimaryBackground));
    flags.setLooper(gfx::CreateShadowDrawLooper(GetCardShadows()));
    canvas->sk_canvas()->drawRRect(inner_rrect, flags);
    flags.setLooper(nullptr);

    // No outline, as for the page panel: on a light window only the same
    // barely-there edge.
    const SkColor edge_color = GetSplitPaneEdgeColor(*color_provider);
    if (SkColorGetA(edge_color)) {
      flags.setColor(edge_color);
      canvas->sk_canvas()->drawDRRect(outer_rrect, inner_rrect, flags);
    }
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    // Presses on the card's page and buttons don't reach this view.
    if (!event.IsOnlyLeftMouseButton()) {
      return false;
    }
    controller_->CloseSoon();
    return true;
  }

  bool AcceleratorPressed(const ui::Accelerator& accelerator) override {
    // Leave Escape to the toolbar and the rest of the window when they have
    // focus.
    const views::FocusManager* const focus_manager = GetFocusManager();
    const views::View* const focused =
        focus_manager ? focus_manager->GetFocusedView() : nullptr;
    if (focused && !Contains(focused)) {
      return false;
    }
    controller_->CloseSoon();
    return true;
  }

 private:
  void OnOpenAsTabPressed() {
    // The button goes away with the overlay, so not while it handles the
    // press.
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&PeekController::OpenAsTab,
                                  controller_->GetWeakPtr()));
  }

  void OnClosePressed() { controller_->CloseSoon(); }

  void OnSplitPressed() {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&PeekController::OpenInSplit,
                                  controller_->GetWeakPtr()));
  }

  const raw_ptr<PeekController> controller_;
  raw_ptr<views::WebView> web_view_ = nullptr;
  raw_ptr<views::ImageButton> open_as_tab_button_ = nullptr;
  raw_ptr<views::ImageButton> close_button_ = nullptr;
  raw_ptr<views::ImageButton> split_button_ = nullptr;
};

BEGIN_METADATA(PeekOverlay)
END_METADATA

PeekController::PeekController(BrowserView* browser_view)
    : Peek(browser_view->browser()), browser_view_(browser_view) {
  if (views::View* contents = browser_view_->contents_container()) {
    contents_observation_.Observe(contents);
  }
  if (views::Widget* widget = browser_view_->GetWidget()) {
    widget_observation_.Observe(widget);
  }
}

PeekController::~PeekController() {
  Close(/*focus_page=*/false);
}

base::WeakPtr<PeekController> PeekController::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

bool PeekController::CanOpen() const {
  if (!widget_observation_.IsObserving() ||
      browser_view_->browser()->GetType() !=
          BrowserWindowInterface::TYPE_NORMAL ||
      browser_view_->IsFullscreen() || !browser_view_->GetWidget()->IsVisible()) {
    return false;
  }
  const views::View* const contents = browser_view_->contents_container();
  return contents && contents->parent() && contents->GetVisible() &&
         !contents->bounds().IsEmpty();
}

bool PeekController::Open(content::WebContents* source,
                          const content::OpenURLParams& params) {
  BrowserWindowInterface* const browser = browser_view_->browser();
  tabs::TabInterface* const tab =
      source ? tabs::TabInterface::MaybeGetFromContents(source) : nullptr;
  if (!CanOpen() || !tab || !tab->IsActivated() ||
      tab->GetBrowserWindowInterface() != browser) {
    return false;
  }
  // Only one page is peeked at a time.
  Close(/*focus_page=*/false);

  // Create the page as a link opened in a new tab would be, in the same
  // container as the page it came from. It only becomes a tab, and gets the
  // tab helpers that come with one, if it's opened as a tab.
  Profile* const profile = browser->GetProfile();
  NavigateParams nav_params(browser, params.url, params.transition);
  nav_params.disposition = WindowOpenDisposition::kNewForegroundTab;
  nav_params.source_contents = source;
  nav_params.source_site_instance =
      params.source_site_instance
          ? params.source_site_instance
          : source->GetPrimaryMainFrame()->GetSiteInstance();
  content::WebContents::CreateParams create_params(
      profile, tab_util::GetSiteInstanceForNewTab(
                   profile, params.url,
                   containers::GetStoragePartitionConfigToInherit(nav_params)));
  create_params.context = browser_view_->GetWidget()->GetNativeWindow();
  contents_ = content::WebContents::Create(create_params);
  contents_->SetDelegate(this);

  overlay_ = browser_view_->AddChildView(
      std::make_unique<PeekOverlay>(this, contents_.get()));
  UpdateBounds();

  // Peek belongs to the tab it was opened over.
  tab_subscriptions_.push_back(tab->RegisterWillDeactivate(base::BindRepeating(
      &PeekController::OnTabWillDeactivate, base::Unretained(this))));
  tab_subscriptions_.push_back(tab->RegisterWillDetach(base::BindRepeating(
      &PeekController::OnTabWillDetach, base::Unretained(this))));

  content::OpenURLParams load_params = params;
  load_params.frame_tree_node_id = content::FrameTreeNodeId();
  load_params.should_replace_current_entry = false;
  load_params.disposition = WindowOpenDisposition::kCurrentTab;
  contents_->GetController().LoadURLWithParams(
      content::NavigationController::LoadURLParams(load_params));

  overlay_->web_view()->RequestFocus();
  return true;
}

std::unique_ptr<content::WebContents> PeekController::TakeContents() {
  tab_subscriptions_.clear();
  if (overlay_) {
    PeekOverlay* const overlay = overlay_.get();
    overlay_ = nullptr;
    overlay->web_view()->SetWebContents(nullptr);
    browser_view_->RemoveChildViewT(overlay);
  }
  if (contents_) {
    contents_->SetDelegate(nullptr);
  }
  return std::move(contents_);
}

void PeekController::Close(bool focus_page) {
  if (!overlay_ && !contents_) {
    return;
  }
  views::FocusManager* const focus_manager = browser_view_->GetFocusManager();
  const views::View* const focused =
      focus_manager ? focus_manager->GetFocusedView() : nullptr;
  const bool had_focus = overlay_ && focused && overlay_->Contains(focused);

  // The overlay lets go of the page before the page is destroyed.
  TakeContents().reset();

  if (focus_page && had_focus) {
    if (views::WebView* web_view = browser_view_->GetActiveContentsWebView()) {
      web_view->RequestFocus();
    }
  }
}

void PeekController::CloseSoon() {
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PeekController::Close,
                                weak_factory_.GetWeakPtr(),
                                /*focus_page=*/true));
}

void PeekController::OpenAsTab() {
  if (!contents_) {
    return;
  }
  TabStripModel* const model = browser_view_->browser()->GetTabStripModel();
  int index = model->active_index();
  if (index == TabStripModel::kNoTab) {
    Close(/*focus_page=*/false);
    return;
  }
  // The new tab goes after the active tab, and after the rest of its split.
  if (const std::optional<split_tabs::SplitTabId> split =
          model->GetActiveTab()->GetSplit()) {
    for (tabs::TabInterface* split_tab :
         model->GetSplitData(*split)->ListTabs()) {
      index = std::max(index, model->GetIndexOfTab(split_tab));
    }
  }
  const std::optional<tab_groups::TabGroupId> group =
      model->GetTabGroupForTab(index);

  // Moving the WebContents keeps the page as it is. Its tab helpers attach
  // when the tab strip wraps it in a tab, as for pages that open in popups.
  std::unique_ptr<content::WebContents> contents = TakeContents();
  model->InsertWebContentsAt(
      index + 1, std::move(contents),
      AddTabTypes::ADD_ACTIVE | AddTabTypes::ADD_INHERIT_OPENER, group);
}

void PeekController::OpenInSplit() {
  if (!contents_) {
    return;
  }
  TabStripModel* const model = browser_view_->browser()->GetTabStripModel();
  const int index = model->active_index();
  if (index == TabStripModel::kNoTab || model->GetActiveTab()->GetSplit()) {
    OpenAsTab();
    return;
  }
  const std::optional<tab_groups::TabGroupId> group =
      model->GetTabGroupForTab(index);
  int add_types = AddTabTypes::ADD_INHERIT_OPENER;
  if (model->IsTabPinned(index)) {
    add_types |= AddTabTypes::ADD_PINNED;
  }

  // The new tab must not be active when it joins the split: AddToNewSplit()
  // pairs it with the active tab.
  std::unique_ptr<content::WebContents> contents = TakeContents();
  content::WebContents* const raw_contents = contents.get();
  model->InsertWebContentsAt(index + 1, std::move(contents), add_types, group);
  const int new_index = model->GetIndexOfWebContents(raw_contents);
  if (new_index == TabStripModel::kNoTab) {
    return;
  }
  model->AddToNewSplit(
      {new_index},
      split_tabs::SplitTabVisualData(split_tabs::SplitTabLayout::kSideBySide),
      split_tabs::SplitTabCreatedSource::kLinkClick);
  model->ActivateTabAt(model->GetIndexOfWebContents(raw_contents));
}

void PeekController::UpdateBounds() {
  views::View* const contents = browser_view_->contents_container();
  if (!overlay_ || !contents || !contents->parent()) {
    return;
  }
  overlay_->SetBoundsRect(views::View::ConvertRectToTarget(
      contents->parent(), browser_view_, contents->bounds()));
  if (MultiContentsView* const multi_contents =
          browser_view_->multi_contents_view()) {
    overlay_->SetCornerRadii(multi_contents->GetBackgroundRadii());
  }
}

void PeekController::OnTabWillDeactivate(tabs::TabInterface* tab) {
  // The tab strip is still changing, so close afterwards.
  tab_subscriptions_.clear();
  CloseSoon();
}

void PeekController::OnTabWillDetach(tabs::TabInterface* tab,
                                     tabs::TabInterface::DetachReason reason) {
  tab_subscriptions_.clear();
  CloseSoon();
}

content::WebContents* PeekController::OpenURLFromTab(
    content::WebContents* source,
    const content::OpenURLParams& params,
    base::OnceCallback<void(content::NavigationHandle&)>
        navigation_handle_callback) {
  if (!source || source != contents_.get()) {
    return nullptr;
  }
  switch (params.disposition) {
    case WindowOpenDisposition::kCurrentTab: {
      // Links navigate within Peek.
      base::WeakPtr<content::NavigationHandle> handle =
          source->GetController().LoadURLWithParams(
              content::NavigationController::LoadURLParams(params));
      if (navigation_handle_callback && handle) {
        std::move(navigation_handle_callback).Run(*handle);
      }
      return source;
    }
    case WindowOpenDisposition::kNewForegroundTab:
    case WindowOpenDisposition::kNewBackgroundTab:
    case WindowOpenDisposition::kNewWindow:
    case WindowOpenDisposition::kNewPopup:
    case WindowOpenDisposition::kNewSplitView:
    case WindowOpenDisposition::kSingletonTab:
    case WindowOpenDisposition::kSwitchToTab: {
      // Links that would open a tab or window open in a background tab,
      // leaving Peek open. Peek has no popup blocker, so they need a click.
      if (!params.user_gesture) {
        return nullptr;
      }
      content::OpenURLParams tab_params = params;
      tab_params.disposition = WindowOpenDisposition::kNewBackgroundTab;
      tab_params.frame_tree_node_id = content::FrameTreeNodeId();
      return browser_view_->browser()->OpenURL(
          tab_params, std::move(navigation_handle_callback));
    }
    case WindowOpenDisposition::kSaveToDisk:
      // An alt-clicked link.
      MaybeDownloadAltClickedLink(source, params);
      return nullptr;
    default:
      // Downloads and the rest are handled by the window as usual.
      return browser_view_->browser()->OpenURL(
          params, std::move(navigation_handle_callback));
  }
}

content::WebContents* PeekController::AddNewContents(
    content::WebContents* source,
    std::unique_ptr<content::WebContents> new_contents,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    bool user_gesture,
    bool* was_blocked) {
  // Peek has no popup blocker, so only windows opened by a click are let
  // through. Popups open as popups, so that sign-in flows work; anything else
  // opens in a background tab.
  if (!user_gesture) {
    if (was_blocked) {
      *was_blocked = true;
    }
    return nullptr;
  }
  return chrome::AddWebContents(
      browser_view_->browser(), /*source_contents=*/nullptr,
      std::move(new_contents), target_url,
      disposition == WindowOpenDisposition::kNewPopup
          ? WindowOpenDisposition::kNewPopup
          : WindowOpenDisposition::kNewBackgroundTab,
      window_features);
}

void PeekController::CloseContents(content::WebContents* source) {
  if (source == contents_.get()) {
    CloseSoon();
  }
}

bool PeekController::HandleContextMenu(
    content::RenderFrameHost& render_frame_host,
    const content::ContextMenuParams& params) {
  // Chrome's context menu expects a page with the tab helpers of a tab, which
  // Peek's page doesn't have, so there is none.
  return true;
}

content::KeyboardEventProcessingResult PeekController::PreHandleKeyboardEvent(
    content::WebContents* source,
    const input::NativeWebKeyboardEvent& event) {
  // Escape always closes Peek, even when the page would handle it.
  if (event.GetType() == blink::WebInputEvent::Type::kRawKeyDown &&
      event.windows_key_code == ui::VKEY_ESCAPE &&
      !(event.GetModifiers() & blink::WebInputEvent::kKeyModifiers)) {
    CloseSoon();
    return content::KeyboardEventProcessingResult::HANDLED;
  }
  return content::KeyboardEventProcessingResult::NOT_HANDLED;
}

bool PeekController::HandleKeyboardEvent(
    content::WebContents* source,
    const input::NativeWebKeyboardEvent& event) {
  // The window's shortcuts work while Peek has focus.
  return unhandled_keyboard_event_handler_.HandleKeyboardEvent(
      event, browser_view_->GetFocusManager());
}

void PeekController::OnViewBoundsChanged(views::View* observed_view) {
  UpdateBounds();
}

void PeekController::OnWidgetDestroying(views::Widget* widget) {
  Close(/*focus_page=*/false);
  contents_observation_.Reset();
  widget_observation_.Reset();
}

}  // namespace rime
