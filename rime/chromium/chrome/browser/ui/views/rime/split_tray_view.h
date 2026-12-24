// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TRAY_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TRAY_VIEW_H_

#include <array>
#include <optional>

#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view.h"

namespace rime {

// Sits behind the split pages in the page panel and paints the soft shadow of
// each page's card, header row included, and on a light frame a barely-there
// edge around it. It leaves the cards themselves clear, except to darken a
// glass new tab page's, and ignores events.
class SplitTrayView : public views::View {
  METADATA_HEADER(SplitTrayView, views::View)

 public:
  SplitTrayView();
  SplitTrayView(const SplitTrayView&) = delete;
  SplitTrayView& operator=(const SplitTrayView&) = delete;
  ~SplitTrayView() override;

  // The two pages' cards, in this view's coordinates, and which one is
  // active, if any.
  void SetPanes(const gfx::Rect& first,
                const gfx::Rect& second,
                std::optional<int> active_index);

  // The cards lifted off the tray by a drag, which leave no shadow behind.
  void SetLiftedPanes(const std::array<bool, 2>& lifted);

  // The cards, in the order of SetPanes(), whose pages are glass new tab
  // pages. The tray darkens those cards itself, as the page panel does for
  // the new tab page alone.
  void SetGlassPanes(const std::array<bool, 2>& glass);

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  std::array<gfx::Rect, 2> panes_;
  std::optional<int> active_index_;
  std::array<bool, 2> lifted_ = {false, false};
  std::array<bool, 2> glass_ = {false, false};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TRAY_VIEW_H_
