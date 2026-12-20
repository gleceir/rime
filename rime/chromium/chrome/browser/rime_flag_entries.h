// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Included in the middle of kFeatureEntries in about_flags.cc.
#ifndef CHROME_BROWSER_RIME_FLAG_ENTRIES_H_
#define CHROME_BROWSER_RIME_FLAG_ENTRIES_H_
    {rime::kWindowBackdropSwitch, "Window material",
     "The Windows 11 material behind browser windows when \"Use native frame "
     "materials\" is on in Appearance settings. Rime flag.",
     kOsWin, MULTI_VALUE_TYPE(rime::kWindowBackdropChoices)},
#endif  // CHROME_BROWSER_RIME_FLAG_ENTRIES_H_
