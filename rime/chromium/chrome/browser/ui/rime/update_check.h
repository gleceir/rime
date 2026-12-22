// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_UPDATE_CHECK_H_
#define CHROME_BROWSER_UI_RIME_UPDATE_CHECK_H_

#include <memory>
#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/timer/timer.h"
#include "url/gurl.h"

class BrowserWindowInterface;

namespace network {
class SimpleURLLoader;
}

namespace ui {
class SimpleMenuModel;
}

namespace rime {

// Tells the user when a newer Rime is ready to build. Rime is built locally
// and has no updater: a release build (rime/utils/rime_build_info.py) knows
// the GitHub repository it was built from and its commit's time, and asks
// GitHub whether that public repository has newer commits since, such as a
// merge of a new Helium version. The app menu then links to them.
//
// Dev builds never check. Checks follow the browser updates setting of Rime
// services, so turning that off turns this off too.
class UpdateCheck {
 public:
  static UpdateCheck* Get();

  UpdateCheck(const UpdateCheck&) = delete;
  UpdateCheck& operator=(const UpdateCheck&) = delete;

  // Starts checking shortly after startup and then every few hours. Does
  // nothing after the first call, or in a dev build.
  void Start();

  // Whether the repository has commits newer than this build.
  bool IsUpdateAvailable() const { return update_page_.is_valid(); }
  // The page listing the repository's commits, or an empty URL.
  const GURL& update_page() const { return update_page_; }

  // Runs `callback` when newer commits are found.
  base::CallbackListSubscription AddUpdateCallback(
      base::RepeatingClosure callback);

 private:
  friend class base::NoDestructor<UpdateCheck>;

  UpdateCheck();
  ~UpdateCheck();

  void Check();
  void OnCommitsLoaded(std::optional<std::string> body);

  bool started_ = false;
  base::OneShotTimer first_check_timer_;
  base::RepeatingTimer check_timer_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  GURL update_page_;
  base::RepeatingClosureList callbacks_;
  base::WeakPtrFactory<UpdateCheck> weak_factory_{this};
};

// Adds "Update available for Rime" to the app menu when there is one, and
// returns whether it did.
bool AddUpdateMenuItem(ui::SimpleMenuModel* model);

// Opens the list of the repository's commits in a new tab of `browser`.
void OpenUpdatePage(BrowserWindowInterface* browser);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_UPDATE_CHECK_H_
