// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/settings_window.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/strings/strcat.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_init_state.h"
#include "chrome/browser/ui/browser_window/public/browser_collection_observer.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/referrer.h"
#include "content/public/common/url_constants.h"
#include "ui/base/base_window.h"
#include "ui/base/page_transition_types.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace rime {

namespace {

// The window's size, title bar included. Wide enough for the sidebar and a
// pane of 560 pixel rows.
constexpr gfx::Size kWindowSize(920, 700);

GURL GetSettingsWindowUrl(std::string_view pane) {
  std::string spec =
      base::StrCat({chrome::kChromeUISettingsURL, kSettingsWindowPath});
  if (!pane.empty()) {
    base::StrAppend(&spec, {"#", pane});
  }
  return GURL(spec);
}

// Centers the window on the display of the most recently active browser
// window, or on the display for new windows if there is none.
gfx::Rect GetInitialBounds() {
  display::Screen* const screen = display::Screen::Get();
  display::Display display = screen->GetDisplayForNewWindows();
  if (BrowserWindowInterface* const last_active =
          GetLastActiveBrowserWindowInterfaceWithAnyProfile();
      last_active && last_active->GetWindow()) {
    display = screen->GetDisplayMatching(last_active->GetWindow()->GetBounds());
  }
  const gfx::Rect area = display.work_area();
  const int width = std::min(kWindowSize.width(), area.width());
  const int height = std::min(kWindowSize.height(), area.height());
  return gfx::Rect(area.x() + (area.width() - width) / 2,
                   area.y() + (area.height() - height) / 2, width, height);
}

BrowserWindowInterface* FindSettingsWindow(Profile* profile) {
  BrowserWindowInterface* found = nullptr;
  ProfileBrowserCollection::GetForProfile(profile)->ForEach(
      [&found](BrowserWindowInterface* browser) {
        if (IsSettingsWindow(browser)) {
          found = browser;
          return false;
        }
        return true;
      });
  return found;
}

// Closes a profile's settings window with the last of its normal windows, so
// it doesn't outlive the browser it sets. Incognito windows of the profile
// count as normal windows.
class MainWindowsObserver : public BrowserCollectionObserver {
 public:
  static void EnsureObserving() {
    static base::NoDestructor<MainWindowsObserver> observer;
  }

  MainWindowsObserver() {
    observation_.Observe(GlobalBrowserCollection::GetInstance());
  }

  // BrowserCollectionObserver:
  void OnBrowserClosed(BrowserWindowInterface* closed) override {
    if (closed->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
      return;
    }
    Profile* const profile = closed->GetProfile()->GetOriginalProfile();
    bool main_window_left = false;
    BrowserWindowInterface* settings_window = nullptr;
    GlobalBrowserCollection::GetInstance()->ForEach(
        [&](BrowserWindowInterface* browser) {
          if (browser == closed || browser->IsDeleteScheduled() ||
              browser->GetProfile()->GetOriginalProfile() != profile) {
            return true;
          }
          if (IsSettingsWindow(browser)) {
            settings_window = browser;
          } else if (browser->GetType() ==
                     BrowserWindowInterface::TYPE_NORMAL) {
            main_window_left = true;
          }
          return true;
        });
    if (settings_window && !main_window_left &&
        settings_window->GetWindow()) {
      // Closes asynchronously, after this notification.
      settings_window->GetWindow()->Close();
    }
  }

 private:
  base::ScopedObservation<GlobalBrowserCollection, BrowserCollectionObserver>
      observation_{this};
};

}  // namespace

bool IsSettingsWindow(const BrowserWindowInterface* browser) {
  if (!browser) {
    return false;
  }
  const BrowserInitState* const init_state = BrowserInitState::From(browser);
  return init_state && init_state->create_params().rime_settings_window;
}

bool IsSettingsWindowUrl(const GURL& url) {
  return url.SchemeIs(content::kChromeUIScheme) &&
         url.host() == chrome::kChromeUISettingsHost &&
         url.path() == base::StrCat({"/", kSettingsWindowPath});
}

void ShowSettingsWindow(Profile* profile, std::string_view pane) {
  if (!profile) {
    return;
  }
  // A guest's original profile can't have windows: guests get the full
  // settings page in a tab, as before.
  if (profile->IsGuestSession()) {
    ShowSingletonTabOverwritingNTP(
        profile, GURL(chrome::kChromeUISettingsURL));
    return;
  }
  profile = profile->GetOriginalProfile();
  MainWindowsObserver::EnsureObserving();

  if (BrowserWindowInterface* const existing = FindSettingsWindow(profile)) {
    if (!pane.empty()) {
      // A change of fragment only; the page shows the pane without reloading.
      if (content::WebContents* const contents =
              existing->GetTabStripModel()->GetActiveWebContents()) {
        contents->GetController().LoadURL(GetSettingsWindowUrl(pane),
                                          content::Referrer(),
                                          ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
                                          std::string());
      }
    }
    existing->GetWindow()->Show();
    existing->GetWindow()->Activate();
    return;
  }

  if (GetBrowserWindowCreationStatusForProfile(*profile) !=
      BrowserWindowInterface::CreationStatus::kOk) {
    return;
  }
  // A trusted popup has no toolbar or address bar. The frame still draws the
  // title row with the window buttons; see BrowserView::ShouldShowWindowTitle.
  BrowserWindowCreateParams params(BrowserWindowInterface::TYPE_POPUP, profile,
                                   /*from_user_gesture=*/true);
  params.is_trusted_source = true;
  params.rime_settings_window = true;
  params.omit_from_session_restore = true;
  params.initial_bounds = GetInitialBounds();
  params.initial_origin_specified =
      BrowserWindowCreateParams::ValueSpecified::kSpecified;
  BrowserWindowInterface* const browser =
      CreateBrowserWindow(std::move(params));
  if (!browser) {
    return;
  }

  content::WebContents::CreateParams create_params(profile);
  if (browser->GetWindow()) {
    create_params.context = browser->GetWindow()->GetNativeWindow();
  }
  std::unique_ptr<content::WebContents> owned_contents =
      content::WebContents::Create(create_params);
  content::WebContents* const contents = owned_contents.get();
  // Becoming a tab gives the contents the tab helpers the settings WebUI
  // needs, such as the autofill client, so it joins the tab strip before the
  // page starts loading.
  browser->GetTabStripModel()->AppendWebContents(std::move(owned_contents),
                                                 /*foreground=*/true);
  content::NavigationController::LoadURLParams load_params(
      GetSettingsWindowUrl(pane));
  load_params.transition_type = ui::PAGE_TRANSITION_AUTO_TOPLEVEL;
  contents->GetController().LoadURLWithParams(load_params);
  browser->GetWindow()->Show();
}

}  // namespace rime
