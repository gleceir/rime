// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/webui/settings/rime_settings_window_handler.h"

#include <string>

#include "base/functional/bind.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/scoped_tabbed_browser_displayer.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/common/webui_url_constants.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/common/url_constants.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_WIN)
#include "base/win/windows_version.h"
#endif

namespace settings {

namespace {

constexpr char16_t kUpdateCheck[] =
    u"Tell me when a newer Rime is ready to build";
constexpr char16_t kUpdateCheckDescription[] =
    u"Every six hours, Rime asks GitHub whether the repository it was built "
    u"from has newer commits, and puts a dot on the app menu if it does. "
    u"Needs Helium services to be on.";

}  // namespace

RimeSettingsWindowHandler::RimeSettingsWindowHandler() = default;

RimeSettingsWindowHandler::~RimeSettingsWindowHandler() = default;

// static
void RimeSettingsWindowHandler::AddStrings(
    content::WebUIDataSource* html_source) {
  // Rime's own strings are English only, so they are set here rather than in
  // generated_resources.grd, whose IDs nearly every file depends on.
  static constexpr struct {
    const char* name;
    const char16_t* value;
  } kStrings[] = {
      {"rimeWindowPaneGeneral", u"General"},
      {"rimeWindowPaneTabs", u"Tabs"},
      {"rimeWindowPaneLinks", u"Links"},
      {"rimeWindowPaneAdvanced", u"Advanced"},
      {"rimeWindowFilterNoResults", u"No settings here match your search."},
      {"rimeWindowFilterMore", u"Search All Settings"},
      {"rimeWindowAllSettings", u"All Settings"},
      // The sidebar's entries are in title case, as Zen's are.
      {"rimeWindowPaneSearch", u"Search Engine"},
      {"rimeWindowPrivacy", u"Privacy and Security"},
      {"rimeWindowServices", u"Helium Services"},
      {"rimeWindowPasswords", u"Password Manager"},
      {"rimeWindowSiteSettings", u"Site Settings"},
      {"rimeWindowExtensions", u"Extensions"},
      {"rimeWindowMoreSettings", u"More settings"},
      {"rimeWindowOpensInTab", u"Opens in a tab"},
      {"rimeWindowStartupPages", u"Pages to open"},
      {"rimeWindowStartupPagesButton", u"Choose…"},
      {"rimeWindowDefaultBrowserIsDefault", u"Rime is your default browser"},
      {"rimeWindowDefaultBrowserNotDefault",
       u"Rime works best as your default browser"},
      {"rimeWindowUpdatesHeader", u"Updates"},
      {"rimeWindowVersion", u"Version"},
      {"rimeWindowAbout", u"About Rime"},
      {"rimeWindowMode", u"Mode"},
      {"rimeWindowModeSystem", u"Same as Windows"},
      {"rimeWindowModeLight", u"Light"},
      {"rimeWindowModeDark", u"Dark"},
      {"rimeWindowWindowHeader", u"Window"},
      {"rimeWindowPagesHeader", u"Web pages"},
      {"rimeWindowFonts", u"Fonts"},
      {"rimeWindowSidebarHeader", u"Sidebar"},
      {"rimeWindowAddressBarHeader", u"Address bar"},
      {"rimeWindowUrlBarShortcuts", u"Show shortcuts when opening a new tab"},
      {"rimeWindowUrlBarShortcutsDescription",
       u"Sites under the floating address bar. Use + to add the page you're "
       u"on, drag to reorder, and right-click to edit or remove"},
      {"rimeWindowUrlBarShortcutsMostVisited",
       u"Fill the rest with your most visited sites"},
      {"rimeWindowToolbar", u"Toolbar buttons"},
      {"rimeWindowToolbarButton", u"Customize…"},
      {"rimeWindowSidebarRight", u"Show the sidebar on the right"},
      {"rimeWindowFramelessPinSidebar", u"Keep the sidebar showing"},
      {"rimeWindowFramelessPinToolbar", u"Keep the toolbar showing"},
      {"rimeWindowTabsBehaviorHeader", u"Opening and switching"},
      {"rimeWindowPinnedHeader", u"Pinned tabs"},
      {"rimeWindowTabGroupsHeader", u"Tab groups"},
      {"rimeWindowSavedGroupsShelf", u"Show saved groups in the sidebar"},
      {"rimeWindowSavedGroupsShelfDescription",
       u"Closed tab groups stay in the sidebar so you can reopen them"},
      {"rimeWindowHoverCardsHeader", u"Tab previews"},
      {"rimeWindowPeekHeader", u"Peek"},
      {"rimeWindowPeekIntro",
       u"Peek opens a link in a card over the page you're on, for a quick "
       u"look. Open it as a tab or in split view from the card's buttons."},
      {"rimeWindowLittleRimeHeader", u"Little Rime"},
      {"rimeWindowLittleRimeIntro",
       u"Little Rime is a small window for one page. Choose Open in Rime to "
       u"move the page into your main window."},
      {"rimeWindowSearchEngine", u"Search engine used in the address bar"},
      {"rimeWindowManageSearchEngines", u"Search engines and site search"},
      {"rimeWindowBrowsingHeader", u"Browsing"},
      {"rimeWindowSystemHeader", u"System"},
      {"rimeWindowRestartNote", u"Takes effect when you restart Rime"},
      {"rimeWindowRestart", u"Restart"},
      {"rimeWindowLanguages", u"Languages and spell check"},
      {"rimeWindowOpen", u"Open"},
      {"rimeWindowToasts", u"Confirmation toasts"},
      {"rimeWindowToastsDescription",
       u"Brief messages such as Link copied. Messages with Undo always show."},
      {"rimeWindowDownloadAnimation", u"Download animation"},
      {"rimeWindowDownloadAnimationDescription",
       u"A new download flies into the downloads button"},
      {"rimeWindowTabSwitcher", u"Tab switcher"},
      {"rimeWindowTabSwitcherDescription",
       u"Shows your tabs in a grid while you hold Ctrl and press Tab"},
      {"rimeWindowPinnedReturn", u"Back to pinned button"},
      {"rimeWindowPinnedReturnDescription",
       u"A pinned tab that has left its page shows an arrow to go back"},
      {"rimeWindowSidebarTabsHeader", u"In the sidebar"},
      {"rimeWindowOffscreenTabsPill", u"Show hidden tabs pill"},
      {"rimeWindowOffscreenTabsPillDescription",
       u"When the current tab is scrolled out of view, a pill takes you back "
       u"to it"},
      {"rimeWindowClearTabs", u"Clear button"},
      {"rimeWindowClearTabsDescription", u"Closes the tabs that aren't pinned"},
      {"rimeWindowTabCleanupHeader", u"Idle tabs"},
      {"rimeWindowTabCleanup", u"Clean up idle tabs"},
      {"rimeWindowTabCleanupDescription",
       u"Moves tabs you haven't used in a while into a saved group"},
      {"rimeWindowTabCleanupAfter", u"Clean up after"},
      {"rimeWindowTabCleanup12Hours", u"12 hours"},
      {"rimeWindowTabCleanup1Day", u"1 day"},
      {"rimeWindowTabCleanup1Week", u"1 week"},
      {"rimeWindowKeepAppSitesAwake", u"Keep app sites awake"},
      {"rimeWindowKeepAppSitesAwakeDescription",
       u"Mail, calendar, chat and music sites such as Gmail, Slack and Spotify "
       u"are never put to sleep, so their notifications and sound keep going"},
      {"rimeWindowTidyTitles", u"Tidy tab titles"},
      {"rimeWindowTidyTitlesDescription",
       u"Leaves out unread counts and site names such as - YouTube"},
      {"rimeWindowSplitViewHeader", u"Split view"},
      {"rimeWindowSplitConfirmClose", u"Confirm before closing a split"},
      {"rimeWindowSplitConfirmCloseDescription",
       u"Closing a split asks for a second click"},
      {"rimeWindowSplitDragMerge", u"Drop a tab on a tab to split"},
      {"rimeWindowSplitDragMergeDescription",
       u"Holding a dragged tab over another tab makes them a split"},
      {"rimeWindowHoverCardActions", u"Hover card buttons"},
      {"rimeWindowHoverCardActionsDescription",
       u"Pin, bookmark or split a tab from its hover card"},
  };
  for (const auto& string : kStrings) {
    html_source->AddString(string.name, string.value);
  }

  // Helium services' update toggle describes Helium's updater, which Rime
  // builds don't have. In Rime it only allows the check for newer commits.
  for (const char* name : {"rimeWindowUpdateCheck", "heliumUpdatesToggle"}) {
    html_source->AddString(name, kUpdateCheck);
  }
  for (const char* name : {"rimeWindowUpdateCheckDescription",
                           "heliumUpdatesToggleDescription"}) {
    html_source->AddString(name, kUpdateCheckDescription);
  }

  // Acrylic needs Windows 11 22H2; see rime::SupportsSystemBackdrop(). The
  // full settings page reads the same value.
#if BUILDFLAG(IS_WIN)
  const bool translucent_supported =
      base::win::GetVersion() >= base::win::Version::WIN11_22H2;
#else
  const bool translucent_supported = true;
#endif
  html_source->AddBoolean("rimeWindowTranslucentSupported",
                          translucent_supported);
  if (!translucent_supported) {
    html_source->AddBoolean("showNativeFrameMaterialsOption", false);
  }
}

void RimeSettingsWindowHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "rimeSettingsWindowOpenInTab",
      base::BindRepeating(&RimeSettingsWindowHandler::HandleOpenInTab,
                          base::Unretained(this)));
}

void RimeSettingsWindowHandler::HandleOpenInTab(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  const GURL url(args[0].GetString());
  // Only browser pages: the window has no business opening the web.
  if (!url.is_valid() || !url.SchemeIs(content::kChromeUIScheme)) {
    return;
  }
  Profile* const profile = Profile::FromWebUI(web_ui())->GetOriginalProfile();
  // Finds or makes a window with tabs. There may be none to find, as the
  // settings window can outlive the others, and none can be made while the
  // browser shuts down or the profile is being deleted.
  chrome::ScopedTabbedBrowserDisplayer displayer(profile);
  BrowserWindowInterface* const browser = displayer.browser_window_interface();
  if (!browser) {
    return;
  }
  // A settings page takes over the settings tab, wherever it is.
  ShowSingletonTabOverwritingNTP(
      browser, url,
      url.host() == chrome::kChromeUISettingsHost
          ? NavigateParams::IGNORE_AND_NAVIGATE
          : NavigateParams::RESPECT);
}

}  // namespace settings
