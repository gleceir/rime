// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/tab_rename.h"

#include <algorithm>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "chrome/browser/ui/rime/tab_custom_title.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/events/types/event_type.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/border.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"

namespace rime {

namespace {

// The inline field reaches a little past the title on each side, so its text
// starts where the title's did: 1 DIP of outline and 3 of padding.
constexpr int kFieldOutset = 4;
constexpr int kFieldPadding = kFieldOutset - 1;
constexpr int kFieldMinHeight = 22;
constexpr int kFieldVerticalPadding = 3;
constexpr float kFieldCornerRadius = 5.0f;

// The narrowest title that gets the field inline. Narrower ones, as in pinned
// tiles and the collapsed sidebar, get the bubble.
constexpr int kMinInlineTitleWidth = 48;

// Rime's teal accent, as on the floating address bar's URLs.
constexpr SkColor kAccentLight = SkColorSetRGB(0x2A, 0x84, 0xA4);
constexpr SkColor kAccentDark = SkColorSetRGB(0x5C, 0xB8, 0xD6);

constexpr char16_t kPlaceholder[] = u"Tab name";
constexpr char16_t kBubbleTitle[] = u"Rename tab";

}  // namespace

// The text field for a tab's name. It keeps the name when it's committed and
// then tells its owner, which removes it.
class TabRenameField : public views::Textfield,
                       public views::TextfieldController {
  METADATA_HEADER(TabRenameField, views::Textfield)

 public:
  // Runs once the field is done, with whether focus should go back to the tab:
  // after Enter or Escape, but not when focus has already moved elsewhere.
  using FinishedCallback = base::OnceCallback<void(bool restore_focus)>;

  TabRenameField(tabs::TabInterface* tab,
                 bool inline_style,
                 FinishedCallback on_finished)
      : tab_(tab->GetHandle()),
        inline_style_(inline_style),
        on_finished_(std::move(on_finished)) {
    if (const std::u16string* custom_title =
            GetTabCustomTitle(tab->GetContents())) {
      had_custom_title_ = true;
      initial_text_ = *custom_title;
    } else if (tab->GetContents()) {
      initial_text_ = std::u16string(tab->GetContents()->GetTitle());
    }
    SetController(this);
    SetText(initial_text_);
    SetPlaceholderText(kPlaceholder);
    GetViewAccessibility().SetName(std::u16string(kPlaceholder));
  }
  TabRenameField(const TabRenameField&) = delete;
  TabRenameField& operator=(const TabRenameField&) = delete;
  ~TabRenameField() override = default;

  bool done() const { return done_; }

  // Keeps the name if `commit`, and tells the owner the field is done.
  void Finish(bool commit, bool restore_focus) {
    if (done_) {
      return;
    }
    done_ = true;
    if (commit) {
      std::u16string text(GetText());
      // Committing the page title unchanged would freeze it as the name.
      if (had_custom_title_ || text != initial_text_) {
        SetTabCustomTitle(tab_.Get(), std::move(text));
      }
    }
    if (on_finished_) {
      std::move(on_finished_).Run(restore_focus);
    }
  }

  // Drops the edit, without keeping it or telling the owner, for when the
  // owner goes away.
  void Abandon() {
    done_ = true;
    on_finished_.Reset();
  }

 private:
  // views::TextfieldController:
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override {
    if (key_event.type() != ui::EventType::kKeyPressed) {
      return false;
    }
    switch (key_event.key_code()) {
      case ui::VKEY_RETURN:
        Finish(/*commit=*/true, /*restore_focus=*/true);
        return true;
      case ui::VKEY_ESCAPE:
        Finish(/*commit=*/false, /*restore_focus=*/true);
        return true;
      default:
        return false;
    }
  }

  // views::Textfield:
  bool SkipDefaultKeyEventProcessing(const ui::KeyEvent& event) override {
    // Escape would otherwise stop the page loading, and Enter could reach the
    // browser's accelerators, before the field saw them.
    if (event.key_code() == ui::VKEY_ESCAPE ||
        event.key_code() == ui::VKEY_RETURN) {
      return true;
    }
    return views::Textfield::SkipDefaultKeyEventProcessing(event);
  }

  void OnBlur() override {
    views::Textfield::OnBlur();
    // Clicking away keeps the name, as in Explorer and Finder.
    Finish(/*commit=*/true, /*restore_focus=*/false);
  }

  void OnThemeChanged() override {
    views::Textfield::OnThemeChanged();
    if (!inline_style_) {
      return;
    }
    const ui::ColorProvider* const provider = GetColorProvider();
    const bool dark =
        provider &&
        color_utils::IsDark(provider->GetColor(ui::kColorPrimaryBackground));
    // Opaque, so the title under it doesn't show through the glass.
    SetBackgroundColor(dark ? SkColorSetRGB(0x2B, 0x2B, 0x2B) : SK_ColorWHITE);
    SetCornerRadius(kFieldCornerRadius);
    SetBorder(views::CreatePaddedBorder(
        views::CreateRoundedRectBorder(1, kFieldCornerRadius,
                                       dark ? kAccentDark : kAccentLight),
        gfx::Insets::VH(0, kFieldPadding)));
  }

  const tabs::TabHandle tab_;
  const bool inline_style_;
  std::u16string initial_text_;
  bool had_custom_title_ = false;
  bool done_ = false;
  FinishedCallback on_finished_;
};

BEGIN_METADATA(TabRenameField)
END_METADATA

TabRenameHelper::TabRenameHelper(views::View* host,
                                 views::Label* title,
                                 TabGetter get_tab)
    : host_(host), title_(title), get_tab_(std::move(get_tab)) {
  title_observation_.Observe(title_);
  rename_requested_subscription_ = AddTabRenameRequestedCallback(
      base::BindRepeating(&TabRenameHelper::OnRenameRequested,
                          base::Unretained(this)));
}

TabRenameHelper::~TabRenameHelper() {
  // The host is going away, maybe with its tab, so drop any edit.
  if (auto* field = static_cast<TabRenameField*>(inline_field_.view())) {
    field->Abandon();
  }
  if (bubble_field_) {
    bubble_field_->Abandon();
  }
  CloseBubble();
}

bool TabRenameHelper::HandleMousePressed(const ui::MouseEvent& event) {
  if (!event.IsOnlyLeftMouseButton() ||
      !(event.flags() & ui::EF_IS_DOUBLE_CLICK) ||
      (event.flags() &
       (ui::EF_SHIFT_DOWN | ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN |
        ui::EF_COMMAND_DOWN)) ||
      IsRenaming() || !CanRenameInline()) {
    return false;
  }

  // Anywhere across the title's width, at any height in the tab.
  gfx::Rect title_bounds = views::View::ConvertRectToTarget(
      title_, host_, title_->GetLocalBounds());
  title_bounds.set_y(0);
  title_bounds.set_height(host_->height());
  if (!title_bounds.Contains(event.location())) {
    return false;
  }

  StartRename();
  return IsRenaming();
}

bool TabRenameHelper::HandleKeyPressed(const ui::KeyEvent& event) {
  if (event.key_code() != ui::VKEY_F2 ||
      (event.flags() & (ui::EF_SHIFT_DOWN | ui::EF_CONTROL_DOWN |
                        ui::EF_ALT_DOWN | ui::EF_COMMAND_DOWN))) {
    return false;
  }
  StartRename();
  return true;
}

void TabRenameHelper::StartRename() {
  tabs::TabInterface* const tab = get_tab_.Run();
  if (!tab || !tab->GetContents() || !host_->GetWidget()) {
    return;
  }
  if (auto* field = static_cast<TabRenameField*>(inline_field_.view())) {
    field->RequestFocus();
    return;
  }
  if (bubble_widget_) {
    return;
  }
  if (CanRenameInline()) {
    StartInlineRename(tab);
  } else {
    StartBubbleRename(tab);
  }
}

bool TabRenameHelper::IsRenaming() const {
  return inline_field_.view() || bubble_widget_;
}

void TabRenameHelper::OnRenameRequested(tabs::TabInterface* tab) {
  // Both tab strips can hold a view of the tab; only the one shown renames.
  if (tab == get_tab_.Run() && host_->IsDrawn()) {
    StartRename();
  }
}

bool TabRenameHelper::CanRenameInline() const {
  return title_->GetVisible() && title_->width() >= kMinInlineTitleWidth &&
         host_->IsDrawn();
}

void TabRenameHelper::StartInlineRename(tabs::TabInterface* tab) {
  auto field = std::make_unique<TabRenameField>(
      tab, /*inline_style=*/true,
      base::BindOnce(&TabRenameHelper::OnInlineFieldFinished,
                     weak_ptr_factory_.GetWeakPtr()));
  field->SetFontList(title_->font_list());
  field->SetTextColorId(ui::kColorPrimaryForeground);
  // The tab's layout places its own children only.
  field->SetProperty(views::kViewIgnoredByLayoutKey, true);
  TabRenameField* const field_ptr = host_->AddChildView(std::move(field));
  inline_field_.SetView(field_ptr);
  UpdateInlineFieldBounds();
  field_ptr->SelectAll(/*reversed=*/false);
  field_ptr->RequestFocus();
}

void TabRenameHelper::StartBubbleRename(tabs::TabInterface* tab) {
  bubble_delegate_ = std::make_unique<views::BubbleDialogDelegate>(
      host_.get(), views::BubbleBorder::TOP_LEFT,
      views::BubbleBorder::STANDARD_SHADOW, /*autosize=*/false);
  views::BubbleDialogDelegate* const delegate = bubble_delegate_.get();
  delegate->SetTitle(std::u16string(kBubbleTitle));
  delegate->SetShowCloseButton(false);
  delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  delegate->set_internal_name("RimeTabRename");

  auto field = std::make_unique<TabRenameField>(
      tab, /*inline_style=*/false,
      base::BindOnce(
          [](base::WeakPtr<TabRenameHelper> helper, bool restore_focus) {
            if (helper) {
              helper->CloseBubble();
            }
          },
          weak_ptr_factory_.GetWeakPtr()));
  field->SetDefaultWidthInChars(24);
  bubble_field_ = delegate->SetContentsView(std::move(field));
  delegate->SetInitiallyFocusedView(bubble_field_);

  bubble_widget_ = views::BubbleDialogDelegate::CreateBubble(
      delegate, base::BindOnce(&TabRenameHelper::OnBubbleClosed,
                               weak_ptr_factory_.GetWeakPtr()));
  bubble_widget_->Show();
  bubble_field_->SelectAll(/*reversed=*/false);
}

void TabRenameHelper::UpdateInlineFieldBounds() {
  views::View* const field = inline_field_.view();
  if (!field) {
    return;
  }
  gfx::Rect bounds = views::View::ConvertRectToTarget(
      title_, host_, title_->GetLocalBounds());
  const int height =
      std::max(kFieldMinHeight, bounds.height() + 2 * kFieldVerticalPadding);
  bounds.Inset(gfx::Insets::VH(0, -kFieldOutset));
  bounds.set_y(bounds.CenterPoint().y() - height / 2);
  bounds.set_height(height);
  bounds.Intersect(host_->GetLocalBounds());
  field->SetBoundsRect(bounds);
}

void TabRenameHelper::OnInlineFieldFinished(bool restore_focus) {
  if (restore_focus) {
    host_->RequestFocus();
  }
  // This runs from the field's own key or focus handling, so remove it later.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<TabRenameHelper> helper) {
                       if (!helper) {
                         return;
                       }
                       if (views::View* field = helper->inline_field_.view()) {
                         helper->inline_field_.SetView(nullptr);
                         helper->host_->RemoveChildViewT(field);
                       }
                     },
                     weak_ptr_factory_.GetWeakPtr()));
}

void TabRenameHelper::OnBubbleClosed(views::Widget::ClosedReason reason) {
  // Clicking away closes the bubble; that keeps the name, as blur does inline.
  if (bubble_field_ && !bubble_field_->done()) {
    bubble_field_->Finish(/*commit=*/true, /*restore_focus=*/false);
  }
  CloseBubble();
}

void TabRenameHelper::CloseBubble() {
  bubble_field_ = nullptr;
  if (!bubble_widget_) {
    return;
  }
  std::unique_ptr<views::Widget> widget = std::move(bubble_widget_);
  std::unique_ptr<views::BubbleDialogDelegate> delegate =
      std::move(bubble_delegate_);
  // This may run from the field's key handling, so hide the bubble now and
  // delete it later.
  widget->Hide();
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](std::unique_ptr<views::Widget> widget,
                        std::unique_ptr<views::BubbleDialogDelegate> delegate) {
                       // The widget must go before its delegate.
                       widget.reset();
                       delegate.reset();
                     },
                     std::move(widget), std::move(delegate)));
}

void TabRenameHelper::OnViewBoundsChanged(views::View* observed_view) {
  UpdateInlineFieldBounds();
}

void TabRenameHelper::OnViewVisibilityChanged(views::View* observed_view,
                                              views::View* starting_view,
                                              bool visible) {
  // The title went away, e.g. the sidebar collapsed: keep what was typed.
  if (visible) {
    return;
  }
  if (auto* field = static_cast<TabRenameField*>(inline_field_.view())) {
    field->Finish(/*commit=*/true, /*restore_focus=*/false);
  }
}

}  // namespace rime
