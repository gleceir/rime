// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PAGE_TITLE_LABEL_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PAGE_TITLE_LABEL_H_

#include <string>

#include "base/functional/callback.h"
#include "components/prefs/pref_change_registrar.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/label.h"

class PrefService;

namespace gfx {
class FontList;
class Rect;
}  // namespace gfx

namespace rime {

// The page title shown in a dimmer color after the site in the address bar
// while it is at rest, as in Aside. It ignores events, so a click on it lands
// on the omnibox underneath.
class PageTitleLabel : public views::Label,
                       public content::WebContentsObserver {
  METADATA_HEADER(PageTitleLabel, views::Label)

 public:
  // `on_change` runs when the title or the minimal location bar pref changes,
  // so the owner can lay the label out again.
  PageTitleLabel(const gfx::FontList& font_list,
                 PrefService* prefs,
                 base::RepeatingClosure on_change);
  PageTitleLabel(const PageTitleLabel&) = delete;
  PageTitleLabel& operator=(const PageTitleLabel&) = delete;
  ~PageTitleLabel() override;

  // Follows the title of `contents`, which may be null.
  void SetWebContents(content::WebContents* contents);

  // Places the label after the omnibox text, or hides it. `text_area` is the
  // omnibox's text area in the parent's coordinates, `text_width` the width of
  // the text drawn there and `omnibox_text` that text. `at_rest` is false while
  // the omnibox has focus or the user is typing.
  void LayoutAfterText(const gfx::Rect& text_area,
                       int text_width,
                       const std::u16string& omnibox_text,
                       bool at_rest);

  // views::Label:
  void OnThemeChanged() override;

 private:
  // content::WebContentsObserver:
  void TitleWasSet(content::NavigationEntry* entry) override;
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;

  void RefreshTitle();

  std::u16string title_;
  PrefChangeRegistrar pref_change_registrar_;
  base::RepeatingClosure on_change_;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PAGE_TITLE_LABEL_H_
