// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_TAB_TITLE_TIDY_H_
#define CHROME_BROWSER_UI_RIME_TAB_TITLE_TIDY_H_

#include <string>

class GURL;

namespace rime {

// `title`, the title of a page at `url`, as tabs show it with
// rime.tidy_tab_titles on, so the tab list is easier to scan, as in Dia:
// - without an unread counter in front, as in "(3) " or "[12] ";
// - on a few well-known sites, without the site's name at the end, as in
//   " - YouTube" or " | LinkedIn", or at the start, as in GitHub's
//   "GitHub - ", and on Gmail without the account too.
// Only the shown title changes; the page's own title is kept. A title that
// would come out empty is returned as it is.
std::u16string TidyTabTitle(const std::u16string& title, const GURL& url);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_TAB_TITLE_TIDY_H_
