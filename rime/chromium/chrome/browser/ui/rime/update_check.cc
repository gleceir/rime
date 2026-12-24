// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/update_check.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/stringprintf.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/rime/rime_build_info_buildflags.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "components/helium_services/helium_services_helpers.h"
#include "net/base/load_flags.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/base/window_open_disposition.h"
#include "ui/color/color_id.h"
#include "ui/menus/simple_menu_model.h"

namespace rime {
namespace {

constexpr int64_t kBuildCommitTime = BUILDFLAG(RIME_BUILD_COMMIT_TIME);
constexpr std::string_view kBuildRepo = BUILDFLAG(RIME_BUILD_REPO);

constexpr base::TimeDelta kFirstCheckDelay = base::Minutes(1);
constexpr base::TimeDelta kCheckInterval = base::Hours(6);
// The answer lists at most one commit; this is far more than it needs.
constexpr size_t kMaxBodySize = 256 * 1024;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("rime_update_check", R"(
      semantics {
        sender: "Rime update check"
        description:
          "Asks GitHub whether the public repository this build of Rime was "
          "built from has newer commits, such as a new Helium version, to "
          "tell the user a newer Rime is ready to build."
        trigger: "A minute after startup, then every six hours."
        data:
          "The repository's name and the time of the commit this build was "
          "built from, both public. No cookies or other credentials."
        destination: OTHER
        destination_other: "api.github.com"
      }
      policy {
        cookies_allowed: NO
        setting:
          "Allow automatic browser updates in Helium services settings, or "
          "turning off Helium services."
        policy_exception_justification: "Not implemented."
      })");

// The time just after this build's commit, as GitHub's "since" parameter
// wants it: "2026-12-22T10:04:51Z".
std::string GetSinceParameter() {
  base::Time::Exploded exploded;
  (base::Time::UnixEpoch() + base::Seconds(kBuildCommitTime + 1))
      .UTCExplode(&exploded);
  return base::StringPrintf("%04d-%02d-%02dT%02d:%02d:%02dZ", exploded.year,
                            exploded.month, exploded.day_of_month,
                            exploded.hour, exploded.minute, exploded.second);
}

// Whether the user allows browser update checks.
bool UpdateChecksAllowed() {
  BrowserWindowInterface* const browser =
      GetLastActiveBrowserWindowInterfaceWithAnyProfile();
  if (!browser) {
    return false;
  }
  Profile* const profile = browser->GetProfile()->GetOriginalProfile();
  return helium::ShouldAccessUpdateService(*profile->GetPrefs());
}

}  // namespace

// static
UpdateCheck* UpdateCheck::Get() {
  static base::NoDestructor<UpdateCheck> instance;
  return instance.get();
}

UpdateCheck::UpdateCheck() = default;
UpdateCheck::~UpdateCheck() = default;

void UpdateCheck::Start() {
  if (started_ || kBuildCommitTime <= 0 || kBuildRepo.empty()) {
    return;
  }
  started_ = true;
  first_check_timer_.Start(FROM_HERE, kFirstCheckDelay,
                           base::BindOnce(&UpdateCheck::Check,
                                          weak_factory_.GetWeakPtr()));
  check_timer_.Start(FROM_HERE, kCheckInterval,
                     base::BindRepeating(&UpdateCheck::Check,
                                         weak_factory_.GetWeakPtr()));
}

base::CallbackListSubscription UpdateCheck::AddUpdateCallback(
    base::RepeatingClosure callback) {
  return callbacks_.Add(std::move(callback));
}

void UpdateCheck::Check() {
  if (loader_ || IsUpdateAvailable() || !UpdateChecksAllowed() ||
      !g_browser_process) {
    return;
  }

  // Commits on the default branch made after this build's own commit.
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(base::StrCat({"https://api.github.com/repos/", kBuildRepo,
                                    "/commits?per_page=1&since=",
                                    GetSinceParameter()}));
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->load_flags = net::LOAD_DISABLE_CACHE;
  request->headers.SetHeader("Accept", "application/vnd.github+json");

  loader_ = network::SimpleURLLoader::Create(std::move(request),
                                             kTrafficAnnotation);
  loader_->DownloadToString(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&UpdateCheck::OnCommitsLoaded,
                     weak_factory_.GetWeakPtr()),
      kMaxBodySize);
}

void UpdateCheck::OnCommitsLoaded(std::optional<std::string> body) {
  loader_.reset();
  if (!body) {
    return;
  }
  std::optional<base::Value> commits = base::JSONReader::Read(
      *body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!commits || !commits->is_list() || commits->GetList().empty()) {
    return;
  }
  // The repository has moved on since this build: show what's new.
  update_page_ =
      GURL(base::StrCat({"https://github.com/", kBuildRepo, "/commits"}));
  callbacks_.Notify();
}

bool AddUpdateMenuItem(ui::SimpleMenuModel* model) {
  if (!UpdateCheck::Get()->IsUpdateAvailable()) {
    return false;
  }
  model->AddItemWithIcon(
      IDC_RIME_OPEN_UPDATE,
      l10n_util::GetStringFUTF16(IDS_IWA_UPDATE_PENDING_NOTIFICATION_TITLE,
                                 l10n_util::GetStringUTF16(IDS_PRODUCT_NAME)),
      ui::ImageModel::FromVectorIcon(kRocketLaunchIcon, ui::kColorMenuIcon,
                                     16));
  return true;
}

void OpenUpdatePage(BrowserWindowInterface* browser) {
  const GURL& page = UpdateCheck::Get()->update_page();
  if (page.is_valid()) {
    browser->OpenGURL(page, WindowOpenDisposition::kNewForegroundTab);
  }
}

}  // namespace rime
