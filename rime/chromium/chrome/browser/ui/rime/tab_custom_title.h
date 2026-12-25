// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_TAB_CUSTOM_TITLE_H_
#define CHROME_BROWSER_UI_RIME_TAB_CUSTOM_TITLE_H_

#include <map>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"

namespace content {
class WebContents;
}  // namespace content

namespace tabs {
class TabInterface;
}  // namespace tabs

// A name the user gave a tab, shown in place of its page title in the tab
// strip, the hover card and tab search. It's kept with the tab's WebContents,
// written to the session as tab extra data, and restored with the tab.
namespace rime {

// The longest name a tab can have, in UTF-16 code units.
inline constexpr size_t kMaxTabCustomTitleLength = 256;

// Returns the tab's name, or nullptr if it has none.
const std::u16string* GetTabCustomTitle(const content::WebContents* contents);
bool HasTabCustomTitle(const tabs::TabInterface* tab);

// Names the tab `title`, trimmed of whitespace and cut to
// kMaxTabCustomTitleLength. An empty title resets the tab to its page title.
// Updates the tab's views and writes the name to the session.
void SetTabCustomTitle(tabs::TabInterface* tab, std::u16string title);

// Asks the tab's view to start editing its name inline, e.g. from the tab
// context menu. Does nothing if no view is listening.
void RequestTabRename(tabs::TabInterface* tab);

using TabRenameRequestedCallback =
    base::RepeatingCallback<void(tabs::TabInterface*)>;
base::CallbackListSubscription AddTabRenameRequestedCallback(
    TabRenameRequestedCallback callback);

// Session extra data. Restores the name from a restored tab's extra data, and
// returns the extra data to write for a tab, which is empty without a name.
void RestoreTabCustomTitle(
    content::WebContents* contents,
    const std::map<std::string, std::string>& extra_data);
std::map<std::string, std::string> GetTabCustomTitleExtraData(
    content::WebContents* contents);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_TAB_CUSTOM_TITLE_H_
