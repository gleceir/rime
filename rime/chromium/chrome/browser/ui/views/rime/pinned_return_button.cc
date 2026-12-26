// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/pinned_return_button.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/helium_pins_service.h"
#include "chrome/browser/ui/tabs/helium_pins_tab_controller.h"
#include "chrome/browser/ui/tabs/helium_pins_util.h"
#include "chrome/browser/ui/tabs/pinned_tab_service_factory.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "chrome/browser/ui/tabs/tab_strip_user_gesture_details.h"
#include "chrome/browser/ui/views/rime/pinned_tile_icons.h"
#include "chrome/browser/ui/views/rime/rime_design.h"
#include "chrome/browser/ui/views/rime/rime_toast.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/events/event.h"
#include "ui/events/event_handler.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

#if defined(USE_AURA)
#include "ui/aura/window.h"
#include "ui/aura/window_observer.h"
#endif

namespace rime {

namespace {

// The favicon's size, which the arrow is drawn at, and how far the button
// reaches past it on each side, so it's a little easier to hit.
constexpr int kIconSize = 16;
constexpr int kHitOutset = 2;

// How long the favicon takes to fade into the arrow, as in Dia.
constexpr base::TimeDelta kFadeDuration = kMotionQuick;

// How opaque the arrow is while it's pressed.
constexpr float kPressedOpacity = 0.6f;

constexpr char16_t kReturnTooltip[] = u"Back to pinned page";
constexpr char16_t kSeparateTooltip[] = u"Move to a new tab";
constexpr char16_t kSeparateToast[] = u"Moved to a new tab";

bool IsCtrlKey(ui::KeyboardCode key) {
  return key == ui::VKEY_CONTROL || key == ui::VKEY_LCONTROL ||
         key == ui::VKEY_RCONTROL;
}

// Moves the page of the pinned tab into a regular tab right after the pinned
// tabs, and selects it. The WebContents itself moves, so the page keeps its
// state, history and scroll position, as Peek's Open as Tab does. The pin gets
// a fresh WebContents, in the pin's container if it has one, which loads the
// pinned URL in the background.
void SeparateFromPin(tabs::TabHandle handle) {
  tabs::TabInterface* const tab = handle.Get();
  if (!tab || tab->IsSplit() || !helium_pins::CanReturnToPinnedUrl(tab)) {
    return;
  }

  helium_pins::HeliumPinsTabController* const controller =
      helium_pins::GetPersistentPinController(tab);
  BrowserWindowInterface* const browser = tab->GetBrowserWindowInterface();
  TabStripModel* const model = browser->GetTabStripModel();
  if (!controller || !model->delegate()->IsTabStripEditable()) {
    return;
  }

  Profile* const profile = browser->GetProfile();
  const GURL pinned_url = controller->pinned_url();
  content::WebContents::CreateParams params(profile);
  if (helium_pins::HeliumPinsService* const pins_service =
          PinnedTabServiceFactory::GetForProfile(profile)) {
    if (const std::optional<content::StoragePartitionConfig> config =
            pins_service->GetStoragePartitionConfig(controller->pin_id())) {
      params.site_instance =
          content::SiteInstance::CreateForFixedStoragePartition(
              profile, pinned_url, *config);
    }
  }
  params.initially_hidden = true;

  // The tab strip swaps the pin's WebContents as it does when a tab is
  // discarded, so the pin keeps its place, its pin and its controller.
  std::unique_ptr<content::WebContents> page = model->DiscardWebContents(
      tab->GetContents(), content::WebContents::Create(params));

  model->InsertWebContentsAt(model->IndexOfFirstNonPinnedTab(), std::move(page),
                             AddTabTypes::ADD_ACTIVE);

  // The pin's new WebContents has a new session ID, so its pin is written
  // to the session again before it returns.
  controller->SetPinnedUrl(pinned_url);
  controller->ReturnToPinnedUrl();

  ToastSpec toast;
  toast.icon = &kPinnedSeparateIcon;
  toast.text = kSeparateToast;
  ShowToast(browser, std::move(toast));
}

}  // namespace

// Tells the button when Ctrl goes down or up while it's hovered. Keys go to
// whatever has focus, often the page, so this watches the window's events
// before they reach it. It never handles them.
class PinnedReturnButton::ModifierWatcher : public ui::EventHandler
#if defined(USE_AURA)
    ,
                                            public aura::WindowObserver
#endif
{
 public:
  explicit ModifierWatcher(PinnedReturnButton* button) : button_(button) {
#if defined(USE_AURA)
    if (views::Widget* const widget = button->GetWidget()) {
      window_ = widget->GetNativeWindow();
    }
    if (window_) {
      window_->AddPreTargetHandler(this);
      window_->AddObserver(this);
    }
#endif
  }
  ModifierWatcher(const ModifierWatcher&) = delete;
  ModifierWatcher& operator=(const ModifierWatcher&) = delete;
  ~ModifierWatcher() override { Stop(); }

  // ui::EventHandler:
  void OnKeyEvent(ui::KeyEvent* event) override {
    if (IsCtrlKey(event->key_code())) {
      button_->SetCtrlDown(event->type() == ui::EventType::kKeyPressed);
    } else {
      button_->SetCtrlDown(event->IsControlDown());
    }
  }

#if defined(USE_AURA)
  // aura::WindowObserver:
  void OnWindowDestroying(aura::Window* window) override { Stop(); }
#endif

 private:
  void Stop() {
#if defined(USE_AURA)
    if (window_) {
      window_->RemovePreTargetHandler(this);
      window_->RemoveObserver(this);
      window_ = nullptr;
    }
#endif
  }

  const raw_ptr<PinnedReturnButton> button_;
#if defined(USE_AURA)
  raw_ptr<aura::Window> window_ = nullptr;
#endif
};

PinnedReturnButton::PinnedReturnButton(
    tabs::TabHandle tab_handle,
    base::RepeatingCallback<void(float)> set_favicon_opacity)
    : views::Button(base::BindRepeating(&PinnedReturnButton::OnPressed,
                                        base::Unretained(this))),
      tab_handle_(tab_handle),
      set_favicon_opacity_(std::move(set_favicon_opacity)) {
  // The tab view places it over the favicon itself.
  SetProperty(views::kViewIgnoredByLayoutKey, true);
  // The tab menu has the same commands for the keyboard.
  SetFocusBehavior(FocusBehavior::NEVER);
  SetInstallFocusRingOnFocus(false);
  fade_.SetSlideDuration(kFadeDuration);
  UpdateTooltip();
  SetVisible(false);

  // The tab is missing in some unit tests.
  tabs::TabInterface* const tab = tab_handle.Get();
  if (BrowserWindowInterface* const browser =
          tab ? tab->GetBrowserWindowInterface() : nullptr) {
    pref_change_registrar_.Init(browser->GetProfile()->GetPrefs());
    pref_change_registrar_.Add(
        prefs::kPinnedReturnButton,
        base::BindRepeating(&PinnedReturnButton::Refresh,
                            base::Unretained(this)));
  }
}

PinnedReturnButton::~PinnedReturnButton() = default;

void PinnedReturnButton::SetFaviconBounds(const gfx::Rect& favicon_bounds) {
  has_favicon_ = !favicon_bounds.IsEmpty();
  if (has_favicon_) {
    gfx::Rect bounds = favicon_bounds;
    bounds.Outset(kHitOutset);
    SetBoundsRect(bounds);
  }
  Refresh();
}

void PinnedReturnButton::SetIconColor(SkColor color) {
  if (icon_color_ == color) {
    return;
  }
  icon_color_ = color;
  SchedulePaint();
}

void PinnedReturnButton::Refresh() {
  const bool show = ShouldShow();
  if (!show && fade_.GetCurrentValue() > 0) {
    // The tab is back at its pinned URL: its favicon shows again at once.
    fade_.Reset(0);
    set_favicon_opacity_.Run(1.0f);
  }
  SetVisible(show);
  UpdateTooltip();
}

bool PinnedReturnButton::OnMousePressed(const ui::MouseEvent& event) {
  // Middle clicks and the context menu go to the tab.
  if (!event.IsOnlyLeftMouseButton()) {
    return false;
  }
  return views::Button::OnMousePressed(event);
}

void PinnedReturnButton::OnMouseEntered(const ui::MouseEvent& event) {
  SetCtrlDown(event.IsControlDown());
  views::Button::OnMouseEntered(event);
}

void PinnedReturnButton::OnMouseMoved(const ui::MouseEvent& event) {
  SetCtrlDown(event.IsControlDown());
  views::Button::OnMouseMoved(event);
}

void PinnedReturnButton::StateChanged(ButtonState old_state) {
  views::Button::StateChanged(old_state);
  const bool hovered =
      GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
  if (hovered && GetVisible()) {
    if (!modifier_watcher_) {
      modifier_watcher_ = std::make_unique<ModifierWatcher>(this);
    }
    fade_.Show();
  } else {
    modifier_watcher_.reset();
    fade_.Hide();
  }
  SchedulePaint();
}

void PinnedReturnButton::PaintButtonContents(gfx::Canvas* canvas) {
  const double value = fade_.GetCurrentValue();
  if (value <= 0) {
    return;
  }
  const bool separate = ctrl_down_ && CanSeparate();
  float opacity = static_cast<float>(value);
  if (GetState() == STATE_PRESSED) {
    opacity *= kPressedOpacity;
  }
  const SkColor color = SkColorSetA(
      icon_color_, static_cast<U8CPU>(SkColorGetA(icon_color_) * opacity));
  // Drawn at the favicon's own place, on whole DIPs, so its strokes land on
  // the pixels they were fitted to.
  canvas->DrawImageInt(
      gfx::CreateVectorIcon(separate ? kPinnedSeparateIcon : kPinnedReturnIcon,
                            kIconSize, color),
      kHitOutset, kHitOutset);
}

void PinnedReturnButton::AnimationProgressed(const gfx::Animation* animation) {
  if (animation != &fade_) {
    views::Button::AnimationProgressed(animation);
    return;
  }
  set_favicon_opacity_.Run(1.0f -
                           static_cast<float>(animation->GetCurrentValue()));
  SchedulePaint();
}

void PinnedReturnButton::RemovedFromWidget() {
  modifier_watcher_.reset();
  views::Button::RemovedFromWidget();
}

bool PinnedReturnButton::ShouldShow() const {
  tabs::TabInterface* const tab = tab_handle_.Get();
  if (!has_favicon_ || !tab || !tab->IsPinned() ||
      !tab->GetBrowserWindowInterface() ||
      !pref_change_registrar_.prefs() ||
      !pref_change_registrar_.prefs()->GetBoolean(prefs::kPinnedReturnButton)) {
    return false;
  }
  return helium_pins::CanReturnToPinnedUrl(tab);
}

bool PinnedReturnButton::CanSeparate() const {
  // A pin in a split stays with its partner; it can only return.
  tabs::TabInterface* const tab = tab_handle_.Get();
  return tab && !tab->IsSplit();
}

void PinnedReturnButton::SetCtrlDown(bool ctrl_down) {
  if (ctrl_down_ == ctrl_down) {
    return;
  }
  ctrl_down_ = ctrl_down;
  UpdateTooltip();
  SchedulePaint();
}

void PinnedReturnButton::UpdateTooltip() {
  const std::u16string text =
      ctrl_down_ && CanSeparate() ? kSeparateTooltip : kReturnTooltip;
  if (text == GetTooltipText()) {
    return;
  }
  SetTooltipText(text);
  GetViewAccessibility().SetName(text);
}

void PinnedReturnButton::OnPressed(const ui::Event& event) {
  tabs::TabInterface* const tab = tab_handle_.Get();
  if (!tab || !helium_pins::CanReturnToPinnedUrl(tab)) {
    return;
  }

  if (event.IsControlDown() && CanSeparate()) {
    // The tab strip changes under the tab view, so not while it's handling
    // this click.
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&SeparateFromPin, tab_handle_));
    return;
  }

  // The same as the tab menu's Return to pinned URL, which also selects the
  // tab, as a click on the rest of it would. A hibernated pin returns as it's
  // selected rather than loading in the background first.
  helium_pins::ReturnToPinnedUrl(tab);
  TabStripModel* const model =
      tab->GetBrowserWindowInterface()->GetTabStripModel();
  if (model->GetIndexOfTab(tab) != TabStripModel::kNoTab) {
    model->ActivateTab(tab,
                       TabStripUserGestureDetails(
                           TabStripUserGestureDetails::GestureType::kMouse));
  }
}

BEGIN_METADATA(PinnedReturnButton)
END_METADATA

}  // namespace rime
