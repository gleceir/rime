// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/tab_custom_title.h"

#include <utility>

#include "base/containers/map_util.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/session_id.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/invalidate_type.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"

namespace rime {

namespace {

// Session extra data key. An empty value means the tab has no name, which
// clears a name written earlier.
constexpr char kCustomTitleKey[] = "rime.custom_title";

class TabCustomTitle : public content::WebContentsUserData<TabCustomTitle> {
 public:
  ~TabCustomTitle() override = default;

  const std::u16string& title() const { return title_; }
  void set_title(std::u16string title) { title_ = std::move(title); }

 private:
  friend class content::WebContentsUserData<TabCustomTitle>;

  TabCustomTitle(content::WebContents* contents, std::u16string title)
      : content::WebContentsUserData<TabCustomTitle>(*contents),
        title_(std::move(title)) {}

  std::u16string title_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(TabCustomTitle);

base::RepeatingCallbackList<void(tabs::TabInterface*)>&
GetRenameRequestedCallbacks() {
  static base::NoDestructor<
      base::RepeatingCallbackList<void(tabs::TabInterface*)>>
      callbacks;
  return *callbacks;
}

std::u16string Normalize(std::u16string title) {
  std::u16string trimmed;
  base::TrimWhitespace(title, base::TRIM_ALL, &trimmed);
  // Pasted text can carry line breaks, which a tab's one line can't show.
  for (char16_t& c : trimmed) {
    if (c == u'\n' || c == u'\r' || c == u'\t') {
      c = u' ';
    }
  }
  if (trimmed.size() > kMaxTabCustomTitleLength) {
    trimmed.resize(kMaxTabCustomTitleLength);
  }
  return trimmed;
}

// Stores `title` on `contents`, or removes the name if it's empty. Returns
// whether the name changed.
bool StoreTitle(content::WebContents* contents, std::u16string title) {
  TabCustomTitle* const data = TabCustomTitle::FromWebContents(contents);
  if (title.empty()) {
    if (!data) {
      return false;
    }
    contents->RemoveUserData(TabCustomTitle::UserDataKey());
    return true;
  }
  if (!data) {
    TabCustomTitle::CreateForWebContents(contents, std::move(title));
    return true;
  }
  if (data->title() == title) {
    return false;
  }
  data->set_title(std::move(title));
  return true;
}

void PersistTitle(content::WebContents* contents) {
  SessionService* const session_service = SessionServiceFactory::GetForProfile(
      Profile::FromBrowserContext(contents->GetBrowserContext()));
  if (!session_service) {
    return;
  }

  const SessionID window_id =
      sessions::SessionTabHelper::IdForWindowContainingTab(contents);
  const SessionID tab_id = sessions::SessionTabHelper::IdForTab(contents);
  if (!window_id.is_valid() || !tab_id.is_valid()) {
    return;
  }

  const std::u16string* const title = GetTabCustomTitle(contents);
  session_service->AddTabExtraData(
      window_id, tab_id, kCustomTitleKey,
      title ? base::UTF16ToUTF8(*title) : std::string());
}

}  // namespace

const std::u16string* GetTabCustomTitle(const content::WebContents* contents) {
  if (!contents) {
    return nullptr;
  }
  const TabCustomTitle* const data = TabCustomTitle::FromWebContents(contents);
  return data ? &data->title() : nullptr;
}

bool HasTabCustomTitle(const tabs::TabInterface* tab) {
  return tab && GetTabCustomTitle(tab->GetContents());
}

void SetTabCustomTitle(tabs::TabInterface* tab, std::u16string title) {
  if (!tab || !tab->GetContents()) {
    return;
  }

  content::WebContents* const contents = tab->GetContents();
  if (!StoreTitle(contents, Normalize(std::move(title)))) {
    return;
  }

  PersistTitle(contents);
  // The tab strip, hover card, tab search and window title all read the
  // title through TabUIHelper, and refresh on a title change.
  contents->NotifyNavigationStateChanged(content::INVALIDATE_TYPE_TITLE);
}

void RequestTabRename(tabs::TabInterface* tab) {
  if (tab) {
    GetRenameRequestedCallbacks().Notify(tab);
  }
}

base::CallbackListSubscription AddTabRenameRequestedCallback(
    TabRenameRequestedCallback callback) {
  return GetRenameRequestedCallbacks().Add(std::move(callback));
}

void RestoreTabCustomTitle(
    content::WebContents* contents,
    const std::map<std::string, std::string>& extra_data) {
  const std::string* const value =
      base::FindOrNull(extra_data, kCustomTitleKey);
  if (!contents || !value || value->empty()) {
    return;
  }
  StoreTitle(contents, Normalize(base::UTF8ToUTF16(*value)));
}

std::map<std::string, std::string> GetTabCustomTitleExtraData(
    content::WebContents* contents) {
  const std::u16string* const title = GetTabCustomTitle(contents);
  if (!title) {
    return {};
  }
  return {{kCustomTitleKey, base::UTF16ToUTF8(*title)}};
}

}  // namespace rime
