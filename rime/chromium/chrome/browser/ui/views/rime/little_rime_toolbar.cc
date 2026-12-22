// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/little_rime_toolbar.h"

#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/command_observer.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/rime/aside_icons.h"
#include "chrome/browser/ui/views/rime/frame_chip_colors.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "components/strings/grit/components_strings.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/flex_layout.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"

namespace rime {
namespace {

// The Open in Rime button: a pill on the window material with the address
// bar's height and corners.
constexpr int kPillPadding = 10;
constexpr int kPillGap = 7;
constexpr int kMarkSize = 14;
// Space between the row's items, and at its start.
constexpr int kItemGap = 6;
constexpr int kRowStartMargin = 6;

void OpenInRime(BrowserWindowInterface* browser) {
  chrome::ExecuteCommand(browser, IDC_RIME_OPEN_AS_TAB);
}

// Moves the page into a tab of the main window, as Little Zen's Open in Main
// does.
class OpenInRimeButton : public views::Button {
  METADATA_HEADER(OpenInRimeButton, views::Button)

 public:
  OpenInRimeButton(BrowserWindowInterface* browser,
                   const LocationBarView* location_bar)
      : views::Button(base::BindRepeating(&OpenInRime, browser)),
        location_bar_(location_bar) {
    auto* const layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::VH(0, kPillPadding), kPillGap));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    const std::u16string text = l10n_util::GetStringFUTF16(
        IDS_APP_MANAGEMENT_INTENT_SHARING_APP_OPEN,
        l10n_util::GetStringUTF16(IDS_PRODUCT_NAME));
    mark_ = AddChildView(std::make_unique<views::ImageView>());
    label_ = AddChildView(std::make_unique<views::Label>(text));
    // The same 12.5px text as the tab row's titles.
    label_->SetFontList(label_->font_list().DeriveWithSizeDelta(1));
    for (views::View* child : children()) {
      child->SetCanProcessEventsWithinSubtree(false);
    }

    SetTooltipText(l10n_util::GetStringUTF16(IDS_RIME_OPEN_AS_TAB));
    GetViewAccessibility().SetName(text);
  }
  OpenInRimeButton(const OpenInRimeButton&) = delete;
  OpenInRimeButton& operator=(const OpenInRimeButton&) = delete;
  ~OpenInRimeButton() override = default;

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    gfx::Size size = views::Button::CalculatePreferredSize(available_size);
    size.set_height(location_bar_->GetPreferredSize().height());
    return size;
  }

  void OnBoundsChanged(const gfx::Rect& previous_bounds) override {
    views::Button::OnBoundsChanged(previous_bounds);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  GetRadius());
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    const ui::ColorProvider* const color_provider = GetColorProvider();
    const SkColor foreground =
        color_provider->GetColor(kColorTabForegroundActiveFrameActive);
    const bool dark =
        color_utils::IsDark(color_provider->GetColor(ui::kColorFrameActive));
    // The frost of the new tab page's mark.
    mark_->SetImage(ui::ImageModel::FromVectorIcon(
        vector_icons::kProductIcon,
        dark ? SkColorSetRGB(0xB4, 0xDE, 0xEC) : SkColorSetRGB(0x2A, 0x84, 0xA4),
        kMarkSize));
    label_->SetEnabledColor(foreground);
    label_->SetBackgroundColor(SK_ColorTRANSPARENT);
    SchedulePaint();
  }

  void OnPaintBackground(gfx::Canvas* canvas) override {
    const ui::ColorProvider* const color_provider = GetColorProvider();
    if (!color_provider) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(GetFrameChipColor(
        *color_provider, hovered ? FrameChip::kLocationBarHovered
                                 : FrameChip::kLocationBar));
    canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), GetRadius(), flags);
  }

  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    SchedulePaint();
  }

 private:
  int GetRadius() const {
    return LocationBarView::ComputeBorderRadius(size());
  }

  const raw_ptr<const LocationBarView> location_bar_;
  raw_ptr<views::ImageView> mark_ = nullptr;
  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(OpenInRimeButton)
END_METADATA

// Back, enabled while the page has somewhere to go back to.
class LittleRimeBackButton : public ToolbarButton, public CommandObserver {
  METADATA_HEADER(LittleRimeBackButton, ToolbarButton)

 public:
  explicit LittleRimeBackButton(BrowserWindowInterface* browser)
      : ToolbarButton(base::BindRepeating(
            [](BrowserWindowInterface* browser) {
              chrome::ExecuteCommand(browser, IDC_BACK);
            },
            browser)),
        browser_(browser) {
    SetVectorIcon(kBackIcon);
    SetTooltipText(l10n_util::GetStringUTF16(IDS_TOOLTIP_BACK));
    GetViewAccessibility().SetName(l10n_util::GetStringUTF16(IDS_ACCNAME_BACK));
    chrome::AddCommandObserver(browser_, IDC_BACK, this);
    SetEnabled(chrome::IsCommandEnabled(browser_, IDC_BACK));
  }
  LittleRimeBackButton(const LittleRimeBackButton&) = delete;
  LittleRimeBackButton& operator=(const LittleRimeBackButton&) = delete;
  ~LittleRimeBackButton() override {
    chrome::RemoveCommandObserver(browser_, IDC_BACK, this);
  }

  // CommandObserver:
  void EnabledStateChangedForCommand(int id, bool enabled) override {
    SetEnabled(enabled);
  }

 private:
  const raw_ptr<BrowserWindowInterface> browser_;
};

BEGIN_METADATA(LittleRimeBackButton)
END_METADATA

}  // namespace

void InitLittleRimeToolbar(BrowserWindowInterface* browser,
                           views::View* toolbar,
                           LocationBarView* location_bar) {
  // Popup windows show their address read-only. Little Rime's can be typed
  // in, for New Little Rime and to go somewhere else.
  if (OmniboxViewViews* const omnibox = location_bar->omnibox_view()) {
    omnibox->SetReadOnly(false);
    omnibox->GetViewAccessibility().SetReadOnly(false);
    omnibox->GetViewAccessibility().SetIsEditable(true);
  }

  // As in Little Zen, the toolbar is the window's title row: on the window
  // material, beside the window buttons, with Open in Rime and Back before the
  // address bar.
  toolbar->SetBackground(nullptr);
  if (auto* const layout =
          static_cast<views::FlexLayout*>(toolbar->GetLayoutManager())) {
    layout->SetInteriorMargin(gfx::Insets::TLBR(0, kRowStartMargin, 0, 0));
  }

  auto open_button = std::make_unique<OpenInRimeButton>(browser, location_bar);
  open_button->SetProperty(views::kMarginsKey,
                           gfx::Insets::TLBR(0, 0, 0, kItemGap));
  toolbar->AddChildViewAt(std::move(open_button), 0);

  auto back_button = std::make_unique<LittleRimeBackButton>(browser);
  back_button->SetProperty(views::kMarginsKey,
                           gfx::Insets::TLBR(0, 0, 0, kItemGap));
  toolbar->AddChildViewAt(std::move(back_button), 1);

  location_bar->SetProperty(views::kMarginsKey,
                            gfx::Insets::TLBR(0, 0, 0, kItemGap));
}

}  // namespace rime
