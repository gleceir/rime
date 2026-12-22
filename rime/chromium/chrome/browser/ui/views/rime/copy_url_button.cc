// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/copy_url_button.h"

#include <string>
#include <utility>

#include "base/strings/string_util.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/views/rime/aside_icons.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace rime {

CopyUrlButton::CopyUrlButton(PressedCallback callback)
    : views::ImageButton(std::move(callback)) {
  views::ConfigureVectorImageButton(this);
  std::u16string tooltip = l10n_util::GetStringUTF16(IDS_APP_MENU_COPY_LINK);
  base::RemoveChars(tooltip, u"&", &tooltip);
  SetTooltipText(tooltip);
  SetVisible(false);
}

CopyUrlButton::~CopyUrlButton() = default;

void CopyUrlButton::Update(const GURL& url, bool editing, bool hovered) {
  const bool copyable =
      url.is_valid() && (url.SchemeIsHTTPOrHTTPS() || url.SchemeIsFile());
  SetVisible(copyable && !editing && hovered);
}

void CopyUrlButton::OnThemeChanged() {
  views::ImageButton::OnThemeChanged();
  views::SetImageFromVectorIconWithColor(
      this, kLinkIcon,
      {kColorLocationBarClearAllButtonIcon,
       kColorLocationBarClearAllButtonIconDisabled});
  SetBorder(views::CreateEmptyBorder(
      GetLayoutInsets(LOCATION_BAR_ICON_INTERIOR_PADDING)));
}

BEGIN_METADATA(CopyUrlButton)
END_METADATA

}  // namespace rime
