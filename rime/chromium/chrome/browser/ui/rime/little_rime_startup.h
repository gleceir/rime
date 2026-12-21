// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIME_LITTLE_RIME_STARTUP_H_
#define CHROME_BROWSER_UI_RIME_LITTLE_RIME_STARTUP_H_

#include <vector>

#include "base/command_line.h"

namespace base {
class FilePath;
}

class GURL;
class Profile;

namespace rime {

// Returns the web addresses to open in Little Rime windows for a launch with
// `command_line`, or nothing if the launch should open as usual. A launch
// qualifies when another app opened a link: Windows passes it with
// --single-argument (--source-single-argument once relayed), and every
// argument is an http or https address. Little Rime must also be on for
// `profile`.
std::vector<GURL> GetLittleRimeLaunchUrls(const base::CommandLine& command_line,
                                          const base::FilePath& cur_dir,
                                          Profile* profile);

// `command_line` with its switches but without its arguments.
base::CommandLine GetCommandLineWithoutUrls(
    const base::CommandLine& command_line);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_RIME_LITTLE_RIME_STARTUP_H_
