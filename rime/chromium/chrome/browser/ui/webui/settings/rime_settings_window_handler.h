// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_WEBUI_SETTINGS_RIME_SETTINGS_WINDOW_HANDLER_H_
#define CHROME_BROWSER_UI_WEBUI_SETTINGS_RIME_SETTINGS_WINDOW_HANDLER_H_

#include "base/values.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"

namespace content {
class WebUIDataSource;
}  // namespace content

namespace settings {

// Serves Rime's settings window (chrome/browser/ui/rime/settings_window.h),
// which is the settings WebUI's rime_window.html. Settings that the window
// doesn't have open in a tab of the main window.
class RimeSettingsWindowHandler : public SettingsPageUIHandler {
 public:
  RimeSettingsWindowHandler();
  RimeSettingsWindowHandler(const RimeSettingsWindowHandler&) = delete;
  RimeSettingsWindowHandler& operator=(const RimeSettingsWindowHandler&) =
      delete;
  ~RimeSettingsWindowHandler() override;

  // Adds the window's own strings.
  static void AddStrings(content::WebUIDataSource* html_source);

  // SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override {}
  void OnJavascriptDisallowed() override {}

 private:
  // Opens a chrome:// URL in a tab of the main window and brings it to the
  // front. A settings page reuses the settings tab if there is one.
  void HandleOpenInTab(const base::ListValue& args);
};

}  // namespace settings

#endif  // CHROME_BROWSER_UI_WEBUI_SETTINGS_RIME_SETTINGS_WINDOW_HANDLER_H_
