// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/tab_cleanup.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "chrome/browser/ui/browser_live_tab_context.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/saved_tab_groups/saved_tab_group_utils.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "chrome/browser/ui/views/rime/rime_toast.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "components/saved_tab_groups/public/saved_tab_group.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"
#include "components/saved_tab_groups/public/types.h"
#include "components/sessions/core/live_tab_context.h"
#include "components/sessions/core/session_id.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/sessions/core/tab_restore_types.h"
#include "components/tab_groups/tab_group_color.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "ui/base/mojom/window_open_disposition.mojom-shared.h"
#include "url/gurl.h"

namespace rime {
namespace {

// How often idle tabs are looked for, and how long after the window opens the
// first look is, so session restore has finished.
constexpr base::TimeDelta kCleanupInterval = base::Minutes(30);
constexpr base::TimeDelta kStartupDelay = base::Minutes(1);

// Duplicates and new tab pages hold nothing that would be lost, so they go
// sooner than other tabs.
constexpr base::TimeDelta kDisposableIdle = base::Hours(1);

std::u16string TabCountText(size_t count) {
  return count == 1 ? std::u16string(u"1 tab")
                    : base::NumberToString16(count) + u" tabs";
}

base::TimeDelta GetCleanupThreshold(const PrefService& prefs) {
  switch (static_cast<prefs::TabCleanupAfter>(
      prefs.GetInteger(prefs::kTabCleanupAfter))) {
    case prefs::TabCleanupAfter::k12Hours:
      return base::Hours(12);
    case prefs::TabCleanupAfter::k1Week:
      return base::Days(7);
    case prefs::TabCleanupAfter::k1Day:
    default:
      return base::Days(1);
  }
}

// "Cleaned up · Dec 25", in English like the rest of Rime's own strings.
std::u16string CleanupGroupTitle(base::Time now) {
  static constexpr std::array<const char16_t*, 12> kMonths = {
      u"Jan", u"Feb", u"Mar", u"Apr", u"May", u"Jun",
      u"Jul", u"Aug", u"Sep", u"Oct", u"Nov", u"Dec"};
  base::Time::Exploded exploded;
  now.LocalExplode(&exploded);
  std::u16string title = u"Cleaned up";
  if (exploded.HasValidValues() && exploded.month >= 1 &&
      exploded.month <= 12) {
    title += u" \u00B7 ";
    title += kMonths[exploded.month - 1];
    title += u" ";
    title += base::NumberToString16(exploded.day_of_month);
  }
  return title;
}

bool IsClearable(const tabs::TabInterface* tab) {
  return tab && !tab->IsPinned() && !tab->GetGroup().has_value();
}

// A new tab page that was never navigated away from.
bool IsEmptyNewTabPage(content::WebContents* contents) {
  const GURL& url = contents->GetLastCommittedURL().is_empty()
                        ? contents->GetVisibleURL()
                        : contents->GetLastCommittedURL();
  if (!url.SchemeIs(content::kChromeUIScheme)) {
    return false;
  }
  const bool new_tab_page = url.host() == chrome::kChromeUINewTabHost ||
                            url.host() == chrome::kChromeUINewTabPageHost;
  return new_tab_page && !contents->GetController().CanGoBack();
}

// The address two tabs must share to be duplicates: the page, ignoring the
// part after #.
std::string DuplicateKey(content::WebContents* contents) {
  GURL url = contents->GetLastCommittedURL();
  if (!url.is_valid() || url.is_empty()) {
    return std::string();
  }
  GURL::Replacements replacements;
  replacements.ClearRef();
  return url.ReplaceComponents(replacements).spec();
}

// Whether cleanup may never take `tab`, whatever its idle time. `foreground`
// are the active tab and, for a split, its other half.
bool IsProtected(tabs::TabInterface* tab,
                 const std::vector<tabs::TabInterface*>& foreground) {
  if (tab->IsPinned() || tab->GetGroup().has_value() || tab->IsSplit() ||
      std::ranges::find(foreground, tab) != foreground.end()) {
    return true;
  }
  content::WebContents* const contents = tab->GetContents();
  if (!contents) {
    return true;
  }
  // Sound, screen or tab capture, and pages that would ask before leaving,
  // which is how most pages with unsent text in a field show it.
  return contents->IsCurrentlyAudible() || contents->IsBeingCaptured() ||
         contents->NeedToFireBeforeUnloadOrUnloadEvents();
}

// The tabs, by index, that cleanup would take now.
std::vector<int> FindTabsToCleanUp(TabStripModel& model,
                                   base::TimeDelta threshold) {
  const base::Time now = base::Time::Now();
  const base::TimeDelta disposable_idle = std::min(threshold, kDisposableIdle);
  const std::vector<tabs::TabInterface*> foreground =
      model.GetForegroundTabs();

  // For each address, the copy that stays: a protected copy if there is one,
  // otherwise the one used last.
  struct Keeper {
    int index = -1;
    bool is_protected = false;
    base::Time last_active;
  };
  std::map<std::string, Keeper> keepers;
  std::vector<bool> is_protected(model.count(), true);
  for (int i = 0; i < model.count(); ++i) {
    tabs::TabInterface* const tab = model.GetTabAtIndex(i);
    content::WebContents* const contents = tab ? tab->GetContents() : nullptr;
    if (!contents) {
      continue;
    }
    is_protected[i] = IsProtected(tab, foreground);
    const std::string key = DuplicateKey(contents);
    if (key.empty()) {
      continue;
    }
    const base::Time last_active = contents->GetLastActiveTime();
    auto [it, inserted] = keepers.try_emplace(key);
    Keeper& keeper = it->second;
    const bool better =
        inserted || (is_protected[i] && !keeper.is_protected) ||
        (is_protected[i] == keeper.is_protected &&
         last_active > keeper.last_active);
    if (better) {
      keeper.index = i;
      keeper.is_protected = is_protected[i];
      keeper.last_active = last_active;
    }
  }

  std::vector<int> indices;
  for (int i = 0; i < model.count(); ++i) {
    if (is_protected[i]) {
      continue;
    }
    content::WebContents* const contents = model.GetWebContentsAt(i);
    const base::TimeDelta idle = now - contents->GetLastActiveTime();
    bool take = idle >= threshold;
    if (!take && idle >= disposable_idle) {
      if (IsEmptyNewTabPage(contents)) {
        take = true;
      } else if (const std::string key = DuplicateKey(contents);
                 !key.empty()) {
        auto it = keepers.find(key);
        take = it != keepers.end() && it->second.index != i;
      }
    }
    if (take) {
      indices.push_back(i);
    }
  }
  return indices;
}

// Reopens the tabs and splits closed since `marker`, the newest recently
// closed entry before they were closed, up to `count` of them, oldest first so
// that each goes back where it was.
void UndoClear(base::WeakPtr<BrowserWindowInterface> weak_browser,
               SessionID marker,
               size_t count) {
  BrowserWindowInterface* const browser = weak_browser.get();
  if (!browser) {
    return;
  }
  sessions::TabRestoreService* const service =
      TabRestoreServiceFactory::GetForProfile(browser->GetProfile());
  sessions::LiveTabContext* const context =
      BrowserLiveTabContext::From(browser);
  if (!service || !context) {
    return;
  }
  // Newest first, as the service keeps them.
  std::vector<SessionID> ids;
  for (const auto& entry : service->entries()) {
    if (ids.size() == count || entry->id == marker) {
      break;
    }
    if (entry->type == sessions::tab_restore::TAB ||
        entry->type == sessions::tab_restore::SPLIT) {
      ids.push_back(entry->id);
    }
  }
  // The tabs were closed from the end of the strip backwards, so the newest
  // entry is the first tab; restoring in that order puts each back at its own
  // index.
  for (const SessionID& id : ids) {
    service->RestoreEntryById(context, id,
                              ui::mojom::WindowOpenDisposition::kUnknown);
  }
}

void UndoCleanUp(base::WeakPtr<BrowserWindowInterface> weak_browser,
                 base::Uuid saved_guid) {
  BrowserWindowInterface* const browser = weak_browser.get();
  if (!browser) {
    return;
  }
  tab_groups::TabGroupSyncService* const service =
      tab_groups::TabGroupSyncServiceFactory::GetForProfile(
          browser->GetProfile());
  if (!service) {
    return;
  }
  std::optional<tab_groups::SavedTabGroup> group =
      service->GetGroup(saved_guid);
  if (!group || group->local_group_id().has_value() ||
      group->saved_tabs().empty()) {
    return;
  }
  tab_groups::SavedTabGroupUtils::OpenSavedTabGroup(
      browser, saved_guid, tab_groups::OpeningSource::kOpenedFromRevisitUi,
      service);
}

}  // namespace

size_t CountClearableTabs(const TabStripModel& model) {
  size_t count = 0;
  for (int i = 0; i < model.count(); ++i) {
    if (IsClearable(model.GetTabAtIndex(i))) {
      ++count;
    }
  }
  return count;
}

void ClearUnpinnedTabs(BrowserWindowInterface* browser) {
  if (!browser) {
    return;
  }
  TabStripModel* const model = browser->GetTabStripModel();
  if (!model || model->closing_all()) {
    return;
  }

  std::vector<content::WebContents*> to_close;
  for (int i = model->count() - 1; i >= 0; --i) {
    if (IsClearable(model->GetTabAtIndex(i))) {
      to_close.push_back(model->GetWebContentsAt(i));
    }
  }
  if (to_close.empty()) {
    return;
  }

  // Remember where recently closed stood, for Undo.
  sessions::TabRestoreService* const restore_service =
      TabRestoreServiceFactory::GetForProfile(browser->GetProfile());
  SessionID marker = SessionID::InvalidValue();
  if (restore_service && !restore_service->entries().empty()) {
    marker = restore_service->entries().front()->id;
  }

  // Keep the window open: with nothing pinned or grouped left, a new tab
  // takes the place of the cleared ones.
  if (static_cast<int>(to_close.size()) == model->count()) {
    model->delegate()->AddTabAt(GURL(), -1, /*foreground=*/true);
  } else if (IsClearable(model->GetActiveTab())) {
    // Otherwise move to a tab that stays, so the tabs being closed aren't
    // each activated in turn.
    for (int i = 0; i < model->count(); ++i) {
      if (!IsClearable(model->GetTabAtIndex(i))) {
        model->ActivateTabAt(i);
        break;
      }
    }
  }

  // From the end backwards, so recently closed reopens them in order.
  for (content::WebContents* contents : to_close) {
    if (model->GetIndexOfWebContents(contents) != TabStripModel::kNoTab) {
      model->CloseWebContents(contents,
                              TabCloseTypes::CLOSE_USER_GESTURE |
                                  TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
    }
  }

  ToastSpec spec;
  spec.icon = &::kTabCloseIcon;
  spec.text = u"Closed " + TabCountText(to_close.size());
  if (restore_service) {
    spec.action_label = u"Undo";
    spec.action = base::BindOnce(&UndoClear, browser->GetWeakPtr(), marker,
                                 to_close.size());
  }
  ShowToast(browser, std::move(spec));
}

TabCleanup::TabCleanup(BrowserWindowInterface* browser) : browser_(browser) {
  Profile* const profile = browser_->GetProfile();
  // Saved groups, which hold the cleaned tabs, need a regular profile.
  if (!profile || !profile->IsRegularProfile()) {
    return;
  }
  pref_change_registrar_.Init(profile->GetPrefs());
  pref_change_registrar_.Add(
      prefs::kTabCleanupEnabled,
      base::BindRepeating(&TabCleanup::OnPrefChanged, base::Unretained(this)));
  browser_did_close_subscription_ =
      browser_->RegisterBrowserDidClose(base::BindRepeating(
          &TabCleanup::OnBrowserDidClose, base::Unretained(this)));
  OnPrefChanged();
}

TabCleanup::~TabCleanup() = default;

void TabCleanup::OnPrefChanged() {
  if (!browser_ ||
      !browser_->GetProfile()->GetPrefs()->GetBoolean(
          prefs::kTabCleanupEnabled)) {
    startup_timer_.Stop();
    timer_.Stop();
    return;
  }
  if (!timer_.IsRunning()) {
    timer_.Start(FROM_HERE, kCleanupInterval,
                 base::BindRepeating(&TabCleanup::OnTimer,
                                     base::Unretained(this)));
  }
  if (!startup_timer_.IsRunning()) {
    startup_timer_.Start(
        FROM_HERE, kStartupDelay,
        base::BindOnce(&TabCleanup::OnTimer, base::Unretained(this)));
  }
}

void TabCleanup::OnTimer() {
  CleanUpNow();
}

void TabCleanup::OnBrowserDidClose(BrowserWindowInterface* browser) {
  startup_timer_.Stop();
  timer_.Stop();
  pref_change_registrar_.RemoveAll();
  browser_ = nullptr;
}

size_t TabCleanup::CleanUpNow() {
  if (!browser_ || browser_->IsDeleteScheduled()) {
    return 0;
  }
  Profile* const profile = browser_->GetProfile();
  TabStripModel* const model = browser_->GetTabStripModel();
  if (!model || model->closing_all() || model->empty()) {
    return 0;
  }
  tab_groups::TabGroupSyncService* const service =
      tab_groups::TabGroupSyncServiceFactory::GetForProfile(profile);
  if (!service) {
    return 0;
  }

  const std::vector<int> indices =
      FindTabsToCleanUp(*model, GetCleanupThreshold(*profile->GetPrefs()));
  if (indices.empty()) {
    return 0;
  }

  // Group them, name the group and check that it was saved before closing
  // it, so nothing is closed that couldn't be reopened.
  const tab_groups::TabGroupId group = model->AddToNewGroup(indices);
  model->ChangeTabGroupVisuals(
      group, tab_groups::TabGroupVisualData(
                 CleanupGroupTitle(base::Time::Now()),
                 tab_groups::TabGroupColorId::kGrey, /*is_collapsed=*/true));
  const std::optional<tab_groups::SavedTabGroup> saved =
      service->GetGroup(group);
  if (!saved) {
    // Not saved, which happens while the service is starting: put the tabs
    // back as they were and try again next time.
    std::vector<int> grouped;
    for (int i = 0; i < model->count(); ++i) {
      if (model->GetTabGroupForTab(i) == group) {
        grouped.push_back(i);
      }
    }
    model->RemoveFromGroup(grouped);
    return 0;
  }
  const base::Uuid saved_guid = saved->saved_guid();
  model->CloseAllTabsInGroup(group);

  ToastSpec spec;
  spec.icon = &::kHistoryIcon;
  spec.text = u"Cleaned up " + TabCountText(indices.size());
  spec.action_label = u"Undo";
  spec.action =
      base::BindOnce(&UndoCleanUp, browser_->GetWeakPtr(), saved_guid);
  ShowToast(browser_, std::move(spec));
  return indices.size();
}

}  // namespace rime
