// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_SETTINGS_WINDOW_H_
#define CHROME_BROWSER_UI_RIME_SETTINGS_WINDOW_H_

#include <string_view>

class BrowserWindowInterface;
class GURL;
class Profile;

// Rime's settings window, like Zen's: a small window of its own with the
// settings most people change, and links to the full settings page for the
// rest. It is a popup Browser created with
// BrowserWindowCreateParams::rime_settings_window set, showing
// chrome://settings/rime_window.html, the settings WebUI's second entry point.
// The page draws its sidebar on the window material and its panes in a card.
namespace rime {

// The page the window shows.
inline constexpr char kSettingsWindowPath[] = "rime_window.html";

// Whether `browser` is the settings window.
bool IsSettingsWindow(const BrowserWindowInterface* browser);

// Whether `url` is the settings window's page.
bool IsSettingsWindowUrl(const GURL& url);

// Shows the settings window for `profile`'s original profile, opening it if
// it isn't open and bringing it to the front if it is. `pane` names the pane
// to show, such as "appearance"; empty shows the one last shown, or General.
void ShowSettingsWindow(Profile* profile, std::string_view pane = {});

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_SETTINGS_WINDOW_H_
