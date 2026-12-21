// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/little_rime_toolbar.h"

#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"

namespace rime {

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

  auto button = std::make_unique<ToolbarButton>(base::BindRepeating(
      [](BrowserWindowInterface* browser) {
        chrome::ExecuteCommand(browser, IDC_RIME_OPEN_AS_TAB);
      },
      base::Unretained(browser)));
  button->SetVectorIcon(kOpenInNewIcon);
  const std::u16string label = l10n_util::GetStringUTF16(IDS_RIME_OPEN_AS_TAB);
  button->SetTooltipText(label);
  button->GetViewAccessibility().SetName(label);
  button->SetProperty(views::kMarginsKey, gfx::Insets::VH(0, 4));
  toolbar->AddChildView(std::move(button));
}

}  // namespace rime
