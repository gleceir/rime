// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_FLOAT_PROPERTY_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_FLOAT_PROPERTY_H_

#include "ui/base/class_property.h"

namespace rime {

// Set on both halves of a split's tabs while one of them floats: each half is
// then a pill of its own, rounded all round, rather than one side of a shared
// pill, so neither reaches over to the other.
extern const ui::ClassProperty<bool>* const kSplitHalvesApartKey;

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_FLOAT_PROPERTY_H_
