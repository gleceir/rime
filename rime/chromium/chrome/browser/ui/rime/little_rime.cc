// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/little_rime.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_init_state.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/page_transition_types.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace rime {

namespace {

// The size of the page area. The title bar and toolbar add about 80 DIP, so
// the window is about 960 by 720.
constexpr gfx::Size kPageSize(960, 640);
constexpr int kFrameHeight = 80;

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
  const int width = std::min(kPageSize.width(), area.width());
  const int height =
      std::min(kPageSize.height(), area.height() - kFrameHeight);
  return gfx::Rect(area.x() + (area.width() - width) / 2,
                   area.y() + (area.height() - height - kFrameHeight) / 2,
                   width, height);
}

}  // namespace

bool IsLittleRime(const BrowserWindowInterface* browser) {
  if (!browser) {
    return false;
  }
  const BrowserInitState* const init_state = BrowserInitState::From(browser);
  return init_state && init_state->create_params().rime_little_rime;
}

bool IsLittleRimeEnabled(Profile* profile) {
  return profile && profile->GetPrefs()->GetBoolean(prefs::kLittleRimeEnabled);
}

BrowserWindowInterface* OpenLittleRime(Profile* profile, const GURL& url) {
  if (!profile || GetBrowserWindowCreationStatusForProfile(*profile) !=
                      BrowserWindowInterface::CreationStatus::kOk) {
    return nullptr;
  }

  BrowserWindowCreateParams params(BrowserWindowInterface::TYPE_POPUP, profile,
                                   /*from_user_gesture=*/true);
  params.rime_little_rime = true;
  // A Little Rime window is for one page, so it isn't restored.
  params.omit_from_session_restore = true;
  params.initial_bounds = GetInitialBounds();
  params.initial_origin_specified =
      BrowserWindowCreateParams::ValueSpecified::kSpecified;
  BrowserWindowInterface* const browser =
      CreateBrowserWindow(std::move(params));
  if (!browser) {
    return nullptr;
  }

  content::WebContents::CreateParams create_params(profile);
  if (browser->GetWindow()) {
    create_params.context = browser->GetWindow()->GetNativeWindow();
  }
  std::unique_ptr<content::WebContents> contents =
      content::WebContents::Create(create_params);
  content::NavigationController::LoadURLParams load_params(url);
  load_params.transition_type = ui::PAGE_TRANSITION_AUTO_TOPLEVEL;
  contents->GetController().LoadURLWithParams(load_params);
  browser->GetTabStripModel()->AppendWebContents(std::move(contents),
                                                 /*foreground=*/true);
  browser->GetWindow()->Show();
  return browser;
}

void NewLittleRime(Profile* profile) {
  BrowserWindowInterface* const browser =
      OpenLittleRime(profile, GURL(chrome::kChromeUINewTabURL));
  if (!browser) {
    return;
  }
  if (BrowserWindow* const window = BrowserWindow::FromBrowser(browser)) {
    window->SetFocusToLocationBar(/*is_user_initiated=*/true);
  }
}

void OpenLittleRimeAsTab(BrowserWindowInterface* browser) {
  if (!IsLittleRime(browser)) {
    return;
  }
  TabStripModel* const source = browser->GetTabStripModel();
  const int index = source->active_index();
  if (index == TabStripModel::kNoTab) {
    return;
  }

  // Find or create the target first, so that the app doesn't start shutting
  // down when the Little Rime window closes as the last window.
  Profile* const profile = browser->GetProfile();
  BrowserWindowInterface* target =
      ProfileBrowserCollection::GetForProfile(profile)->FindTabbedBrowser();
  if (!target) {
    if (GetBrowserWindowCreationStatusForProfile(*profile) !=
        BrowserWindowInterface::CreationStatus::kOk) {
      return;
    }
    target = CreateBrowserWindow(
        BrowserWindowCreateParams(profile, /*from_user_gesture=*/true));
    if (!target) {
      return;
    }
  }

  // Moving the WebContents keeps the page as it is, including anything typed
  // into it. Tabs can't move between window types, so the contents move into a
  // new tab. The Little Rime window closes itself once its tab strip is empty.
  std::unique_ptr<content::WebContents> contents =
      source->DetachWebContentsAtForInsertion(index);
  target->GetTabStripModel()->AppendWebContents(std::move(contents),
                                                /*foreground=*/true);
  target->GetWindow()->Show();
  target->GetWindow()->Activate();
}

}  // namespace rime
