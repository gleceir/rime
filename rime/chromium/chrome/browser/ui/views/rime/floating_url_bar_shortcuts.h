// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_SHORTCUTS_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_SHORTCUTS_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/cancelable_task_tracker.h"
#include "components/history/core/browser/history_types.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"
#include "url/gurl.h"

class BrowserView;

namespace rime {

// A row of favicons under the floating bar's text when it opens for a new
// tab, as Dia's new tab page has:
//
//   [your sites] [+] | [most visited]
//
// Your sites come first, in your order (kFloatingBarShortcutSitesPref): drag
// one to move it, and right-click to edit or remove it. The + adds the page
// you're on. After a thin line, the sites you visit most fill the rest of the
// row, from history's top sites, unless kFloatingBarShortcutsMostVisitedPref
// is off; right-click one to keep it or remove it. Sites already pinned in the
// window are left out, since the sidebar has them.
//
// Everything comes from the profile's own prefs, history and favicon
// databases; nothing is fetched.
class FloatingUrlBarShortcuts : public views::View {
  METADATA_HEADER(FloatingUrlBarShortcuts, views::View)

 public:
  // The row's height, under the 48 DIP text row: 36 DIP tiles and the box's
  // 8 DIP bottom padding.
  static constexpr int kHeight = 44;

  // `on_changed` runs when the row gains or loses its tiles, `on_open` when
  // one is clicked, with the click's event flags, and `on_close` when the bar
  // should close, as for a dialog.
  using OpenCallback =
      base::RepeatingCallback<void(const GURL& url, int event_flags)>;
  FloatingUrlBarShortcuts(BrowserView* browser_view,
                          base::RepeatingClosure on_changed,
                          OpenCallback on_open,
                          base::RepeatingClosure on_close);
  FloatingUrlBarShortcuts(const FloatingUrlBarShortcuts&) = delete;
  FloatingUrlBarShortcuts& operator=(const FloatingUrlBarShortcuts&) = delete;
  ~FloatingUrlBarShortcuts() override;

  // Whether the row can show for this window: the pref is on and the window
  // keeps history (not incognito or guest).
  bool IsAllowed() const;

  // Reloads the sites from the prefs and history.
  void Refresh();

  bool has_shortcuts() const { return !children().empty(); }

  // views::View:
  void Layout(PassKey) override;
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  class Tile;
  class AddTile;

  struct Site {
    GURL url;
    std::u16string title;
    bool pinned = false;
  };

  // The user's own sites, from the pref.
  std::vector<Site> GetPinnedSites() const;
  void SetPinnedSites(const std::vector<Site>& sites);
  // The page under the bar, if the + can add it.
  std::optional<Site> GetPageToAdd(const std::vector<Site>& pinned) const;

  void OnMostVisited(const history::MostVisitedURLList& urls);
  void Rebuild(std::vector<Site> sites, std::optional<Site> page_to_add);

  // Menu and button actions.
  void Keep(const GURL& url, const std::u16string& title);
  void Remove(const GURL& url, bool pinned);
  void Edit(const GURL& url);
  void AddPage();
  void ToggleMostVisited();
  bool ShowsMostVisited() const;

  // Dragging one of your sites along the row.
  void DragTile(Tile* tile, int x);
  void EndDrag();

  // Where the line between your sites and the most visited goes, or nullopt.
  std::optional<int> divider_x_;
  raw_ptr<Tile> dragged_ = nullptr;
  int drag_x_ = 0;

  const raw_ptr<BrowserView> browser_view_;
  base::RepeatingClosure on_changed_;
  OpenCallback on_open_;
  base::RepeatingClosure on_close_;
  PrefChangeRegistrar prefs_;
  base::CancelableTaskTracker favicon_tracker_;
  base::WeakPtrFactory<FloatingUrlBarShortcuts> weak_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_SHORTCUTS_H_
