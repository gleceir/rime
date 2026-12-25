// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/peek.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "build/build_config.h"
#include "components/download/public/common/download_source.h"
#include "components/download/public/common/download_url_parameters.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/download_manager.h"
#include "content/public/common/referrer.h"
#include "content/public/browser/render_frame_host.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/frame_tree_node_id.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/web_contents.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>
#endif

namespace rime {

namespace {

// Returns the window's Peek if `contents` is the active tab of a normal window
// that can show it, and Peek is turned on.
Peek* GetPeekForActiveTab(content::WebContents* contents) {
  tabs::TabInterface* const tab =
      contents ? tabs::TabInterface::MaybeGetFromContents(contents) : nullptr;
  if (!tab || !tab->IsActivated()) {
    return nullptr;
  }
  BrowserWindowInterface* const browser = tab->GetBrowserWindowInterface();
  if (!browser || browser->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
      !IsPeekEnabled(browser->GetProfile())) {
    return nullptr;
  }
  Peek* const peek = Peek::From(browser);
  return peek && peek->CanOpen() ? peek : nullptr;
}

// Whether `handle` is a click on a link to another site in a pinned tab.
bool IsLinkToOtherSiteInPinnedTab(content::NavigationHandle& handle) {
  if (!handle.IsInPrimaryMainFrame() || !handle.IsRendererInitiated() ||
      !handle.HasUserGesture() || handle.IsPost() ||
      handle.IsFormSubmission() || handle.IsHistory() ||
      handle.GetReloadType() != content::ReloadType::NONE ||
      !ui::PageTransitionCoreTypeIs(handle.GetPageTransition(),
                                    ui::PAGE_TRANSITION_LINK) ||
      (handle.GetPageTransition() & ui::PAGE_TRANSITION_FORWARD_BACK) ||
      !handle.GetURL().SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  content::WebContents* const contents = handle.GetWebContents();
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  if (!tab || !tab->IsPinned()) {
    return false;
  }
  const GURL& current_url = contents->GetLastCommittedURL();
  return current_url.SchemeIsHTTPOrHTTPS() &&
         !net::registry_controlled_domains::SameDomainOrHost(
             current_url, handle.GetURL(),
             net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
}

prefs::PeekTrigger GetPeekTrigger(Profile* profile) {
  const int value = profile->GetPrefs()->GetInteger(prefs::kPeekTrigger);
  if (value < 0 || value > static_cast<int>(prefs::PeekTrigger::kMaxValue)) {
    return prefs::PeekTrigger::kAlt;
  }
  return static_cast<prefs::PeekTrigger>(value);
}

// Whether a link opened with `disposition` was clicked with `trigger`'s
// modifier. Pages send an alt-click as a download and a shift-click as a new
// window. A ctrl-click asks for a background tab, as a middle click does, so
// the Ctrl key has to be down too.
bool IsTriggerClick(prefs::PeekTrigger trigger,
                    WindowOpenDisposition disposition) {
  switch (trigger) {
    case prefs::PeekTrigger::kAlt:
      return disposition == WindowOpenDisposition::kSaveToDisk;
    case prefs::PeekTrigger::kShift:
      return disposition == WindowOpenDisposition::kNewWindow;
    case prefs::PeekTrigger::kCtrl:
#if BUILDFLAG(IS_WIN)
      return disposition == WindowOpenDisposition::kNewBackgroundTab &&
             (::GetKeyState(VK_CONTROL) & 0x8000);
#else
      return false;
#endif
  }
  return false;
}

// Whether a link opened with `disposition` was clicked with Shift and
// `trigger`'s modifier, which opens it in a split with the current tab. With
// Shift as the trigger, and with Ctrl, it is Ctrl+Shift. Pages send a
// shift-alt-click as a new window, and a ctrl-shift-click as a foreground tab.
bool IsSplitTriggerClick(prefs::PeekTrigger trigger,
                         WindowOpenDisposition disposition) {
#if BUILDFLAG(IS_WIN)
  switch (trigger) {
    case prefs::PeekTrigger::kAlt:
      return disposition == WindowOpenDisposition::kNewWindow &&
             (::GetKeyState(VK_MENU) & 0x8000);
    case prefs::PeekTrigger::kShift:
    case prefs::PeekTrigger::kCtrl:
      return disposition == WindowOpenDisposition::kNewForegroundTab &&
             (::GetKeyState(VK_CONTROL) & 0x8000) &&
             (::GetKeyState(VK_SHIFT) & 0x8000);
  }
#endif
  return false;
}

// Opens a link clicked with Shift and the Peek trigger in a split with
// `source`, as Dia does for Shift+Alt. Chromium's split disposition pairs a
// new tab with the source tab, or, if it is already split, opens the link in
// the other page of the split.
bool MaybeOpenLinkInSplit(BrowserWindowInterface* browser,
                          content::WebContents* source,
                          const content::OpenURLParams& params) {
  if (!source || !browser ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
      !IsPeekEnabled(browser->GetProfile()) || !params.is_renderer_initiated ||
      !params.user_gesture || params.post_data ||
      !ui::PageTransitionCoreTypeIs(params.transition,
                                    ui::PAGE_TRANSITION_LINK) ||
      !params.url.SchemeIsHTTPOrHTTPS() ||
      !IsSplitTriggerClick(GetPeekTrigger(browser->GetProfile()),
                           params.disposition)) {
    return false;
  }
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(source);
  if (!tab || !tab->IsActivated() ||
      tab->GetBrowserWindowInterface() != browser) {
    return false;
  }
  content::OpenURLParams split_params = params;
  split_params.disposition = WindowOpenDisposition::kNewSplitView;
  split_params.frame_tree_node_id = content::FrameTreeNodeId();
  source->OpenURL(split_params, /*navigation_handle_callback=*/{});
  return true;
}

void OpenInPeekLater(base::WeakPtr<content::WebContents> contents,
                     content::OpenURLParams params) {
  if (!contents) {
    return;
  }
  if (Peek* const peek = GetPeekForActiveTab(contents.get());
      peek && peek->Open(contents.get(), params)) {
    return;
  }
  // The window can no longer show Peek, so the link opens in a new tab, as
  // Helium does for links that leave a pinned tab.
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  contents->OpenURL(params, /*navigation_handle_callback=*/{});
}

// Opens links to other sites clicked in a pinned tab in Peek. The tab keeps
// its page, as in Aside.
class PeekNavigationThrottle : public content::NavigationThrottle {
 public:
  explicit PeekNavigationThrottle(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}
  PeekNavigationThrottle(const PeekNavigationThrottle&) = delete;
  PeekNavigationThrottle& operator=(const PeekNavigationThrottle&) = delete;
  ~PeekNavigationThrottle() override = default;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override {
    content::NavigationHandle& handle = *navigation_handle();
    if (!IsLinkToOtherSiteInPinnedTab(handle) ||
        !GetPeekForActiveTab(handle.GetWebContents())) {
      return PROCEED;
    }
    // Keep the request's referrer, initiator and user gesture. The Peek opens
    // after this navigation is cancelled.
    content::OpenURLParams params =
        content::OpenURLParams::FromNavigationHandle(&handle);
    params.frame_tree_node_id = content::FrameTreeNodeId();
    params.should_replace_current_entry = false;
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&OpenInPeekLater,
                                  handle.GetWebContents()->GetWeakPtr(),
                                  std::move(params)));
    return CANCEL_AND_IGNORE;
  }

  const char* GetNameForLogging() override { return "PeekNavigationThrottle"; }
};

}  // namespace

DEFINE_USER_DATA(Peek);

Peek::Peek(BrowserWindowInterface* browser)
    : scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {}

Peek::~Peek() = default;

// static
Peek* Peek::From(BrowserWindowInterface* browser) {
  return browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
}

bool IsPeekEnabled(Profile* profile) {
  return profile && profile->GetPrefs()->GetBoolean(prefs::kPeekEnabled);
}

bool MaybeOpenLinkInPeek(BrowserWindowInterface* browser,
                         content::WebContents* source,
                         const content::OpenURLParams& params) {
  if (MaybeOpenLinkInSplit(browser, source, params)) {
    return true;
  }
  // Links from the context menu are browser-initiated, and window.open()
  // popups don't come through here.
  if (source && browser && params.is_renderer_initiated &&
      params.user_gesture && !params.post_data &&
      ui::PageTransitionCoreTypeIs(params.transition,
                                   ui::PAGE_TRANSITION_LINK) &&
      params.url.SchemeIsHTTPOrHTTPS() &&
      IsTriggerClick(GetPeekTrigger(browser->GetProfile()),
                     params.disposition)) {
    tabs::TabInterface* const tab =
        tabs::TabInterface::MaybeGetFromContents(source);
    if (tab && tab->GetBrowserWindowInterface() == browser) {
      if (Peek* const peek = GetPeekForActiveTab(source);
          peek && peek->Open(source, params)) {
        return true;
      }
    }
  }
  return MaybeDownloadAltClickedLink(source, params);
}

bool MaybeDownloadAltClickedLink(content::WebContents* source,
                                 const content::OpenURLParams& params) {
  if (!source || params.disposition != WindowOpenDisposition::kSaveToDisk ||
      !params.is_renderer_initiated) {
    return false;
  }
  content::RenderFrameHost* frame =
      content::RenderFrameHost::FromID(params.source_render_process_id,
                                       params.source_render_frame_id);
  if (!frame ||
      content::WebContents::FromRenderFrameHost(frame) != source) {
    frame = source->GetPrimaryMainFrame();
  }
  net::NetworkTrafficAnnotationTag traffic_annotation =
      net::DefineNetworkTrafficAnnotation("rime_alt_click_download", R"(
        semantics {
          sender: "Rime Peek"
          description:
            "Downloads a link the user alt-clicked, when Peek doesn't open "
            "it."
          trigger: "The user alt-clicks a link."
          data: "None."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: YES
          cookies_store: "user"
          setting: "This feature cannot be disabled by settings."
          policy_exception_justification: "Not implemented."
        })");
  std::unique_ptr<download::DownloadUrlParameters> download_params =
      frame->CreateDownloadUrlParameters(params.url, traffic_annotation);
  download_params->set_referrer(params.referrer.url);
  download_params->set_referrer_policy(
      content::Referrer::ReferrerPolicyForUrlRequest(params.referrer.policy));
  if (params.initiator_origin) {
    download_params->set_initiator(params.initiator_origin);
  }
  download_params->set_has_user_gesture(params.user_gesture);
  download_params->set_download_source(download::DownloadSource::FROM_RENDERER);
  source->GetBrowserContext()->GetDownloadManager()->DownloadUrl(
      std::move(download_params));
  return true;
}

void MaybeCreateAndAddPeekNavigationThrottle(
    content::NavigationThrottleRegistry& registry) {
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (!handle.IsInPrimaryMainFrame() || !handle.IsRendererInitiated()) {
    return;
  }
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(handle.GetWebContents());
  if (tab && tab->IsPinned()) {
    registry.AddThrottle(std::make_unique<PeekNavigationThrottle>(registry));
  }
}

}  // namespace rime
