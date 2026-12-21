// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/little_rime_startup.h"

#include "base/files/file_path.h"
#include "build/build_config.h"
#include "chrome/browser/ui/rime/little_rime.h"
#include "chrome/browser/ui/startup/startup_tab.h"
#include "chrome/browser/ui/startup/startup_tab_provider.h"
#include "chrome/common/chrome_switches.h"
#include "url/gurl.h"

namespace rime {

std::vector<GURL> GetLittleRimeLaunchUrls(const base::CommandLine& command_line,
                                          const base::FilePath& cur_dir,
                                          Profile* profile) {
#if BUILDFLAG(IS_WIN)
  const bool from_other_app =
      command_line.HasSingleArgumentSwitch() ||
      command_line.HasSwitch(switches::kSourceSingleArgument);
#else
  const bool from_other_app =
      command_line.HasSwitch(switches::kSourceSingleArgument);
#endif
  if (!from_other_app || command_line.HasSwitch(switches::kApp) ||
      command_line.HasSwitch(switches::kAppId) ||
      !IsLittleRimeEnabled(profile)) {
    return {};
  }

  const StartupTabs tabs = StartupTabProviderImpl().GetCommandLineTabs(
      command_line, cur_dir, profile);
  std::vector<GURL> urls;
  for (const StartupTab& tab : tabs) {
    // Files, other schemes and container tabs open as usual.
    if (!tab.url.SchemeIsHTTPOrHTTPS() || tab.is_untrusted_launch ||
        tab.storage_partition_config) {
      return {};
    }
    urls.push_back(tab.url);
  }
  return urls;
}

base::CommandLine GetCommandLineWithoutUrls(
    const base::CommandLine& command_line) {
  base::CommandLine result(command_line.GetProgram());
  for (const auto& [name, value] : command_line.GetSwitches()) {
    result.AppendSwitchNative(name, value);
  }
  return result;
}

}  // namespace rime
