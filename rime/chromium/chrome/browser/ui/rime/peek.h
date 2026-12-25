// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_PEEK_H_
#define CHROME_BROWSER_UI_RIME_PEEK_H_

#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class Profile;

namespace content {
class NavigationThrottleRegistry;
class WebContents;
struct OpenURLParams;
}  // namespace content

// Peek shows a link in a card over the current page, like Arc's Peek and
// Aside's Peek. Shift-clicking a link opens it in Peek, and so does clicking a
// link to another site in a pinned tab. The card can be closed or opened as a
// tab, which moves its page into the tab strip without reloading it.
namespace rime {

// The browser window's Peek, for code outside of views.
class Peek {
 public:
  DECLARE_USER_DATA(Peek);

  Peek(const Peek&) = delete;
  Peek& operator=(const Peek&) = delete;

  static Peek* From(BrowserWindowInterface* browser);

  // Whether the window can show Peek now: it is shown, and not in fullscreen.
  virtual bool CanOpen() const = 0;

  // Opens `params.url` in Peek over `source`, the window's active tab,
  // replacing a Peek that is already open. Returns false if the window can't
  // show Peek now, and then the caller should open the link itself.
  virtual bool Open(content::WebContents* source,
                    const content::OpenURLParams& params) = 0;

 protected:
  explicit Peek(BrowserWindowInterface* browser);
  virtual ~Peek();

 private:
  ui::ScopedUnownedUserData<Peek> scoped_unowned_user_data_;
};

// Whether links clicked with the Peek trigger and links to other sites in
// pinned tabs open in Peek for `profile`.
bool IsPeekEnabled(Profile* profile);

// Called by the browser window for links that a page opens. Opens a link
// clicked with the Peek trigger (Alt, Ctrl or Shift, as set in settings) from
// the active tab of `browser` in Peek, and returns whether it did. An
// alt-clicked link that doesn't open in Peek is downloaded, as it is in
// Chromium, and this returns true for it too. A link clicked with Shift and
// the trigger (Ctrl+Shift when the trigger is Ctrl or Shift) opens in a split
// with the tab instead, and this returns true. Other links, links from the
// context menu and popups are left to the caller.
bool MaybeOpenLinkInPeek(BrowserWindowInterface* browser,
                         content::WebContents* source,
                         const content::OpenURLParams& params);

// Adds a throttle that opens links to other sites clicked in a pinned tab in
// Peek instead of in the tab.
// Downloads an alt-clicked link, which a page sends as a kSaveToDisk OpenURL
// so that Peek can open it instead. Returns false if `params` is anything
// else.
bool MaybeDownloadAltClickedLink(content::WebContents* source,
                                 const content::OpenURLParams& params);

void MaybeCreateAndAddPeekNavigationThrottle(
    content::NavigationThrottleRegistry& registry);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_PEEK_H_
