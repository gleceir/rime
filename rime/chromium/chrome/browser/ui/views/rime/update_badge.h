// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_UPDATE_BADGE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_UPDATE_BADGE_H_

namespace views {
class View;
}

namespace rime {

// Puts a small dot in Rime's teal at the top right of the app menu button
// while a newer Rime is ready to build (update_check.h), so the user knows to
// look in the menu, where "Update available for Rime" shows what's new.
void InstallUpdateBadge(views::View* menu_button);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_UPDATE_BADGE_H_
