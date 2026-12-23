// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SAVED_GROUPS_SHELF_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SAVED_GROUPS_SHELF_H_

#include <memory>

class BrowserWindowInterface;

namespace tabs {
class VerticalTabStripStateController;
}  // namespace tabs

namespace views {
class View;
}  // namespace views

namespace rime {

// As in Dia, closing a tab group keeps it saved, and the expanded sidebar
// lists the closed groups at its foot under a "Saved groups" header. Clicking
// one reopens it at the end of the tab strip; Ctrl- or middle-clicking opens
// it in a new window, and its context menu can also delete it. The header
// folds the list away. The shelf hides itself in the collapsed sidebar,
// without saved tab groups (incognito, guest), when there are no closed
// groups and when rime::prefs::kSavedGroupsShelfEnabled is off.
std::unique_ptr<views::View> CreateSavedGroupsShelf(
    BrowserWindowInterface* browser,
    tabs::VerticalTabStripStateController* state_controller);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SAVED_GROUPS_SHELF_H_
