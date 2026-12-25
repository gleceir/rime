// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_DOWNLOAD_FLIGHT_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_DOWNLOAD_FLIGHT_VIEW_H_

class BrowserView;

namespace rime {

// Dia's "downloads that land": when a download starts, a small card with the
// file's icon and name rises from the bottom of the page panel and flies on a
// curve into the toolbar's downloads button, shrinking and fading as it
// arrives. The button then bounces with squash and stretch while a teal copy
// of its glyph flashes.
//
// Called where Chromium would show its own download-started animation. Returns
// true when rime.download_animation is on, in which case Rime has taken over:
// it shows its flight, or nothing when there's no visible button to fly to.
// Returns false when the pref is off (or animations are off in Windows), so
// Chromium's animation runs as before.
bool MaybeShowDownloadFlight(BrowserView* browser_view);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_DOWNLOAD_FLIGHT_VIEW_H_
