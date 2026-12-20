// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/page_title_label.h"

#include <algorithm>
#include <utility>

#include "base/strings/string_util.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/accessibility/view_accessibility.h"

namespace rime {

namespace {

// Space between the site and the title.
constexpr int kGap = 16;

// Below this there is no room for a useful bit of title.
constexpr int kMinWidth = 32;

}  // namespace

PageTitleLabel::PageTitleLabel(const gfx::FontList& font_list,
                               PrefService* prefs,
                               base::RepeatingClosure on_change)
    : views::Label(std::u16string(), views::Label::CustomFont{font_list}),
      on_change_(std::move(on_change)) {
  SetHorizontalAlignment(gfx::ALIGN_LEFT);
  SetElideBehavior(gfx::ELIDE_TAIL);
  SetAutoColorReadabilityEnabled(false);
  SetSubpixelRenderingEnabled(false);
  SetCanProcessEventsWithinSubtree(false);
  // The omnibox already tells assistive tech where the page is.
  GetViewAccessibility().SetIsIgnored(true);
  SetVisible(false);

  if (prefs) {
    pref_change_registrar_.Init(prefs);
    pref_change_registrar_.Add(prefs::kHeliumMinimalLocationBar, on_change_);
  }
}

PageTitleLabel::~PageTitleLabel() = default;

void PageTitleLabel::SetWebContents(content::WebContents* contents) {
  if (contents != web_contents()) {
    Observe(contents);
  }
  RefreshTitle();
}

void PageTitleLabel::LayoutAfterText(const gfx::Rect& text_area,
                                     int text_width,
                                     const std::u16string& omnibox_text,
                                     bool at_rest) {
  const bool minimal =
      pref_change_registrar_.prefs() &&
      pref_change_registrar_.prefs()->GetBoolean(
          prefs::kHeliumMinimalLocationBar);
  const int x =
      text_area.x() + std::clamp(text_width, 0, text_area.width()) + kGap;
  const int available = text_area.right() - x;
  const bool show = minimal && at_rest && !title_.empty() &&
                    !omnibox_text.empty() && title_ != omnibox_text &&
                    available >= kMinWidth;
  SetVisible(show);
  if (!show) {
    return;
  }
  SetBounds(x, text_area.y(), std::min(GetPreferredSize().width(), available),
            text_area.height());
}

void PageTitleLabel::OnThemeChanged() {
  views::Label::OnThemeChanged();
  SetEnabledColor(GetColorProvider()->GetColor(kColorOmniboxTextDimmed));
}

void PageTitleLabel::TitleWasSet(content::NavigationEntry* entry) {
  RefreshTitle();
}

void PageTitleLabel::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->IsInPrimaryMainFrame()) {
    RefreshTitle();
  }
}

void PageTitleLabel::RefreshTitle() {
  std::u16string title;
  if (web_contents()) {
    // The entry's own title is empty when the page has none, unlike
    // WebContents::GetTitle(), which falls back to the URL.
    if (content::NavigationEntry* entry =
            web_contents()->GetController().GetVisibleEntry()) {
      title = base::CollapseWhitespace(entry->GetTitle(), true);
    }
  }
  if (title == title_) {
    return;
  }
  title_ = std::move(title);
  SetText(title_);
  if (on_change_) {
    on_change_.Run();
  }
}

BEGIN_METADATA(PageTitleLabel)
END_METADATA

}  // namespace rime
