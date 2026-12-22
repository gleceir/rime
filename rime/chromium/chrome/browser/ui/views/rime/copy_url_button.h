// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_COPY_URL_BUTTON_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_COPY_URL_BUTTON_H_

#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/button/image_button.h"

class GURL;

namespace rime {

// The chain button at the trailing end of the location bar, which copies the
// page's URL. Zen has one at the leading end.
class CopyUrlButton : public views::ImageButton {
  METADATA_HEADER(CopyUrlButton, views::ImageButton)

 public:
  explicit CopyUrlButton(PressedCallback callback);
  CopyUrlButton(const CopyUrlButton&) = delete;
  CopyUrlButton& operator=(const CopyUrlButton&) = delete;
  ~CopyUrlButton() override;

  // Shows the button for a page with an address worth copying, while the
  // pointer is over the location bar and the user isn't typing in it.
  void Update(const GURL& url, bool editing, bool hovered);

  // views::ImageButton:
  void OnThemeChanged() override;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_COPY_URL_BUTTON_H_
