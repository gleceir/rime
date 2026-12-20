// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIME_FLAG_CHOICES_H_
#define CHROME_BROWSER_RIME_FLAG_CHOICES_H_

#include "chrome/browser/ui/views/rime/window_backdrop_switches.h"
#include "components/webui/flags/feature_entry.h"

namespace rime {

constexpr const FeatureEntry::Choice kWindowBackdropChoices[] = {
    {"Acrylic", "", ""},
    {"Mica", kWindowBackdropSwitch, kWindowBackdropMica},
    {"Mica Alt", kWindowBackdropSwitch, kWindowBackdropMicaAlt},
};

}  // namespace rime

#endif  // CHROME_BROWSER_RIME_FLAG_CHOICES_H_
