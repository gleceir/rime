// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_LITTLE_RIME_H_
#define CHROME_BROWSER_UI_RIME_LITTLE_RIME_H_

class BrowserWindowInterface;
class GURL;
class Profile;

// Little Rime is a compact window for a single page, like Arc's Little Arc and
// Aside's Little Aside. It is a popup Browser created with
// BrowserWindowCreateParams::rime_little_rime set, so permissions, downloads,
// find and the rest work as in any window. Its toolbar has an editable address
// bar and an Open as Tab button.
namespace rime {

// Whether `browser` is a Little Rime window.
bool IsLittleRime(const BrowserWindowInterface* browser);

// Whether links from other apps should open in Little Rime for `profile`.
bool IsLittleRimeEnabled(Profile* profile);

// Opens `url` in a new Little Rime window, centered on the display of the most
// recently active browser window. Returns the window, or null if no window can
// be created for `profile`.
BrowserWindowInterface* OpenLittleRime(Profile* profile, const GURL& url);

// Opens a Little Rime window on the new tab page, with the address bar
// focused.
void NewLittleRime(Profile* profile);

// Moves the page in the Little Rime window `browser` into a new tab of the
// profile's most recently active normal window, creating one if there is none,
// and closes `browser`. The page is moved, not reloaded.
void OpenLittleRimeAsTab(BrowserWindowInterface* browser);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_LITTLE_RIME_H_
