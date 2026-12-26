// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/floating_url_bar_shortcuts.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/values.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/history/top_sites_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/rime/floating_url_bar.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/rime/floating_url_bar_controller.h"
#include "chrome/browser/ui/views/rime/rime_design.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/favicon/core/favicon_service.h"
#include "components/favicon_base/favicon_types.h"
#include "components/history/core/browser/top_sites.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/prefs/pref_service.h"
#include "components/url_formatter/elide_url.h"
#include "components/url_formatter/url_fixer.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace rime {

namespace {

// The tiles: 36 DIP squares with 16 DIP favicons, 4 DIPs apart. The first
// starts 8 DIPs from the box's edge, as the suggestion rows do, so its favicon
// lines up under the bar's search icon (kFloatingIconCenterX).
constexpr int kTileSize = 36;
constexpr int kTileSpacing = 4;
constexpr int kFaviconSize = 16;
static_assert(kFloatingRowInset + kTileSize / 2 == kFloatingIconCenterX);
// Between your sites and the most visited: a 1 DIP line in a gap this wide,
// 16 DIPs tall and centered on the tiles.
constexpr int kGroupGap = 13;
constexpr int kDividerHeight = 16;
// One row, never more: at most this many sites, fewer in a narrow window.
constexpr size_t kMaxTiles = 8;

constexpr char kUrlKey[] = "url";
constexpr char kTitleKey[] = "title";

enum Command {
  kKeepCommand = 1,
  kEditCommand,
  kRemoveCommand,
  kMostVisitedCommand,
};

DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kShortcutNameField);
DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kShortcutUrlField);

bool IsDarkBox(const views::View* view) {
  const ui::ColorProvider* provider = view->GetColorProvider();
  return provider && color_utils::IsDark(
                         provider->GetColor(kColorOmniboxResultsBackground));
}

std::u16string HostForDisplay(const GURL& url) {
  return url_formatter::FormatUrlForSecurityDisplay(
      url, url_formatter::SchemeDisplay::OMIT_HTTP_AND_HTTPS);
}

// A site's square: a faint tint, as the suggestion rows have, a step brighter
// under the pointer.
void PaintTileBackground(views::Button* tile, gfx::Canvas* canvas) {
  const bool dark = IsDarkBox(tile);
  const views::Button::ButtonState state = tile->GetState();
  const bool active = state == views::Button::STATE_HOVERED ||
                      state == views::Button::STATE_PRESSED;
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(GetFloatingRowColor(dark, /*selected=*/active));
  canvas->DrawRoundRect(tile->GetLocalBounds(), kFloatingRowRadius, flags);
  if (state == views::Button::STATE_PRESSED) {
    flags.setColor(SkColorSetA(dark ? SK_ColorWHITE : SK_ColorBLACK,
                               kPressedAlpha - kHoverAlpha));
    canvas->DrawRoundRect(tile->GetLocalBounds(), kFloatingRowRadius, flags);
  }
}

// Asks for a shortcut's name and address. Only web addresses are taken.
class EditShortcutDelegate : public ui::DialogModelDelegate {
 public:
  using DoneCallback =
      base::OnceCallback<void(const GURL& url, const std::u16string& title)>;
  explicit EditShortcutDelegate(DoneCallback done) : done_(std::move(done)) {}

  void OnAccepted() {
    const std::u16string& name =
        dialog_model()->GetTextfieldByUniqueId(kShortcutNameField)->text();
    const std::u16string& address =
        dialog_model()->GetTextfieldByUniqueId(kShortcutUrlField)->text();
    const GURL url = url_formatter::FixupURL(base::UTF16ToUTF8(address),
                                             std::string());
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || !done_) {
      return;
    }
    std::move(done_).Run(url, name);
  }

 private:
  DoneCallback done_;
};

}  // namespace

// One site.
class FloatingUrlBarShortcuts::Tile : public views::Button,
                                      public views::ContextMenuController,
                                      public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(Tile, views::Button)

 public:
  Tile(FloatingUrlBarShortcuts* row, const Site& site)
      : views::Button(base::BindRepeating(&Tile::OnPressed,
                                          base::Unretained(this))),
        row_(row),
        url_(site.url),
        title_(site.title),
        pinned_(site.pinned) {
    // The omnibox keeps focus, so the bar stays open while the pointer is on
    // a tile.
    SetFocusBehavior(FocusBehavior::NEVER);
    SetTriggerableEventFlags(ui::EF_LEFT_MOUSE_BUTTON |
                             ui::EF_MIDDLE_MOUSE_BUTTON);
    set_context_menu_controller(this);

    const std::u16string host = HostForDisplay(url_);
    SetTooltipText(title_.empty() || title_ == host ? host
                                                    : title_ + u"\n" + host);
    GetViewAccessibility().SetName(title_.empty() ? host : title_);
  }
  Tile(const Tile&) = delete;
  Tile& operator=(const Tile&) = delete;
  ~Tile() override = default;

  const GURL& url() const { return url_; }
  bool pinned() const { return pinned_; }

  void SetFavicon(const gfx::ImageSkia& favicon) {
    favicon_ = favicon;
    SchedulePaint();
  }

  // views::Button:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kTileSize, kTileSize);
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    PaintTileBackground(this, canvas);
    const gfx::ImageSkia icon =
        favicon_.isNull()
            ? gfx::CreateVectorIcon(
                  vector_icons::kGlobeIcon, kFaviconSize,
                  GetColorProvider()->GetColor(kColorOmniboxResultsIcon))
            : favicon_;
    canvas->DrawImageInt(icon, (width() - kFaviconSize) / 2,
                         (height() - kFaviconSize) / 2);
  }

  // Your own sites can be dragged along the row; a drag isn't a click.
  bool OnMousePressed(const ui::MouseEvent& event) override {
    press_x_ = event.x();
    dragging_ = false;
    return views::Button::OnMousePressed(event);
  }

  bool OnMouseDragged(const ui::MouseEvent& event) override {
    if (pinned_ && event.IsOnlyLeftMouseButton()) {
      if (!dragging_ && std::abs(event.x() - press_x_) >
                            views::View::GetHorizontalDragThreshold()) {
        dragging_ = true;
      }
      if (dragging_) {
        row_->DragTile(this, x() + event.x());
        return true;
      }
    }
    return views::Button::OnMouseDragged(event);
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    if (dragging_) {
      dragging_ = false;
      SetState(STATE_NORMAL);
      row_->EndDrag();
      return;
    }
    views::Button::OnMouseReleased(event);
  }

  void OnMouseCaptureLost() override {
    if (dragging_) {
      dragging_ = false;
      row_->EndDrag();
    }
    views::Button::OnMouseCaptureLost();
  }

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override {
    menu_model_ = std::make_unique<ui::SimpleMenuModel>(this);
    if (pinned_) {
      menu_model_->AddItemWithIcon(
          kEditCommand, u"Edit…",
          ui::ImageModel::FromVectorIcon(kEditIcon, ui::kColorMenuIcon,
                                         kFaviconSize));
    } else {
      menu_model_->AddItemWithIcon(
          kKeepCommand, u"Keep in shortcuts",
          ui::ImageModel::FromVectorIcon(kKeepIcon, ui::kColorMenuIcon,
                                         kFaviconSize));
    }
    menu_model_->AddItemWithIcon(
        kRemoveCommand, u"Remove",
        ui::ImageModel::FromVectorIcon(kDeleteIcon, ui::kColorMenuIcon,
                                       kFaviconSize));
    menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
    menu_model_->AddCheckItem(kMostVisitedCommand, u"Show most visited sites");
    menu_runner_ = std::make_unique<views::MenuRunner>(
        menu_model_.get(), views::MenuRunner::CONTEXT_MENU);
    menu_runner_->RunMenuAt(GetWidget(), nullptr,
                            gfx::Rect(point, gfx::Size()),
                            views::MenuAnchorPosition::kTopLeft, source_type);
  }

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdChecked(int command_id) const override {
    return command_id == kMostVisitedCommand && row_->ShowsMostVisited();
  }

  bool IsCommandIdEnabled(int command_id) const override {
    // The row has room for so many of your own.
    return command_id != kKeepCommand ||
           row_->GetPinnedSites().size() < kMaxTiles;
  }

  void ExecuteCommand(int command_id, int event_flags) override {
    // Each of these rebuilds the row, which deletes this tile and the menu
    // that is still running, so they wait until the menu is done.
    base::OnceClosure action;
    const base::WeakPtr<FloatingUrlBarShortcuts> row =
        row_->weak_factory_.GetWeakPtr();
    switch (command_id) {
      case kKeepCommand:
        action = base::BindOnce(&FloatingUrlBarShortcuts::Keep, row, url_,
                                title_);
        break;
      case kEditCommand:
        action = base::BindOnce(&FloatingUrlBarShortcuts::Edit, row, url_);
        break;
      case kRemoveCommand:
        action = base::BindOnce(&FloatingUrlBarShortcuts::Remove, row, url_,
                                pinned_);
        break;
      case kMostVisitedCommand:
        action =
            base::BindOnce(&FloatingUrlBarShortcuts::ToggleMostVisited, row);
        break;
      default:
        return;
    }
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, std::move(action));
  }

 private:
  void OnPressed(const ui::Event& event) {
    row_->on_open_.Run(url_, event.flags());
  }

  const raw_ptr<FloatingUrlBarShortcuts> row_;
  const GURL url_;
  const std::u16string title_;
  const bool pinned_;
  gfx::ImageSkia favicon_;
  int press_x_ = 0;
  bool dragging_ = false;
  std::unique_ptr<ui::SimpleMenuModel> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
};

BEGIN_METADATA(FloatingUrlBarShortcuts, Tile)
END_METADATA

// The + after your sites, which adds the page under the bar.
class FloatingUrlBarShortcuts::AddTile : public views::Button {
  METADATA_HEADER(AddTile, views::Button)

 public:
  AddTile(FloatingUrlBarShortcuts* row, const Site& page)
      : views::Button(base::BindRepeating(&FloatingUrlBarShortcuts::AddPage,
                                          base::Unretained(row))),
        url_(page.url) {
    SetFocusBehavior(FocusBehavior::NEVER);
    const std::u16string text =
        u"Add " + HostForDisplay(page.url) + u" to shortcuts";
    SetTooltipText(text);
    GetViewAccessibility().SetName(text);
  }
  AddTile(const AddTile&) = delete;
  AddTile& operator=(const AddTile&) = delete;
  ~AddTile() override = default;

  const GURL& url() const { return url_; }

  // views::Button:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kTileSize, kTileSize);
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    // No square at rest, so it reads as an action rather than a site.
    if (GetState() == STATE_HOVERED || GetState() == STATE_PRESSED) {
      PaintTileBackground(this, canvas);
    }
    const gfx::ImageSkia icon = gfx::CreateVectorIcon(
        kAddIcon, kFaviconSize,
        GetColorProvider()->GetColor(kColorOmniboxResultsIcon));
    canvas->DrawImageInt(icon, (width() - kFaviconSize) / 2,
                         (height() - kFaviconSize) / 2);
  }

 private:
  const GURL url_;
};

BEGIN_METADATA(FloatingUrlBarShortcuts, AddTile)
END_METADATA

FloatingUrlBarShortcuts::FloatingUrlBarShortcuts(
    BrowserView* browser_view,
    base::RepeatingClosure on_changed,
    OpenCallback on_open,
    base::RepeatingClosure on_close)
    : browser_view_(browser_view),
      on_changed_(std::move(on_changed)),
      on_open_(std::move(on_open)),
      on_close_(std::move(on_close)) {
  // Above the box's own layer, as the location bar is.
  SetPaintToLayer();
  layer()->SetFillsBoundsOpaquely(false);
  GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
  GetViewAccessibility().SetName(u"Shortcuts");

  // Changed from here or from the settings window.
  if (Profile* const profile = browser_view_->GetProfile()) {
    prefs_.Init(profile->GetPrefs());
    const base::RepeatingClosure refresh = base::BindRepeating(
        &FloatingUrlBarShortcuts::Refresh, base::Unretained(this));
    prefs_.Add(kFloatingBarShortcutsPref, refresh);
    prefs_.Add(kFloatingBarShortcutSitesPref, refresh);
    prefs_.Add(kFloatingBarShortcutsMostVisitedPref, refresh);
  }
}

FloatingUrlBarShortcuts::~FloatingUrlBarShortcuts() = default;

bool FloatingUrlBarShortcuts::IsAllowed() const {
  Profile* const profile = browser_view_->GetProfile();
  // Incognito and guest windows don't show what was visited elsewhere.
  return profile && !profile->IsOffTheRecord() &&
         profile->GetPrefs()->GetBoolean(kFloatingBarShortcutsPref);
}

bool FloatingUrlBarShortcuts::ShowsMostVisited() const {
  return browser_view_->GetProfile()->GetPrefs()->GetBoolean(
      kFloatingBarShortcutsMostVisitedPref);
}

std::vector<FloatingUrlBarShortcuts::Site>
FloatingUrlBarShortcuts::GetPinnedSites() const {
  std::vector<Site> sites;
  for (const base::Value& entry :
       browser_view_->GetProfile()->GetPrefs()->GetList(
           kFloatingBarShortcutSitesPref)) {
    if (!entry.is_dict()) {
      continue;
    }
    const std::string* url = entry.GetDict().FindString(kUrlKey);
    const std::string* title = entry.GetDict().FindString(kTitleKey);
    // Only web addresses, whatever ended up in the pref.
    const GURL gurl(url ? *url : std::string());
    if (!gurl.is_valid() || !gurl.SchemeIsHTTPOrHTTPS()) {
      continue;
    }
    sites.push_back(
        {gurl, title ? base::UTF8ToUTF16(*title) : std::u16string(), true});
    if (sites.size() == kMaxTiles) {
      break;
    }
  }
  return sites;
}

void FloatingUrlBarShortcuts::SetPinnedSites(const std::vector<Site>& sites) {
  base::ListValue list;
  for (const Site& site : sites) {
    list.Append(base::DictValue()
                    .Set(kUrlKey, site.url.spec())
                    .Set(kTitleKey, base::UTF16ToUTF8(site.title)));
  }
  browser_view_->GetProfile()->GetPrefs()->SetList(
      kFloatingBarShortcutSitesPref, std::move(list));
}

std::optional<FloatingUrlBarShortcuts::Site>
FloatingUrlBarShortcuts::GetPageToAdd(const std::vector<Site>& pinned) const {
  if (pinned.size() >= kMaxTiles) {
    return std::nullopt;
  }
  content::WebContents* const contents =
      browser_view_->browser()->GetTabStripModel()->GetActiveWebContents();
  if (!contents) {
    return std::nullopt;
  }
  const GURL url = contents->GetLastCommittedURL();
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return std::nullopt;
  }
  for (const Site& site : pinned) {
    if (site.url == url) {
      return std::nullopt;
    }
  }
  return Site{url, contents->GetTitle(), true};
}

void FloatingUrlBarShortcuts::Refresh() {
  if (!IsAllowed()) {
    Rebuild({}, std::nullopt);
    return;
  }
  scoped_refptr<history::TopSites> top_sites =
      ShowsMostVisited()
          ? TopSitesFactory::GetForProfile(browser_view_->GetProfile())
          : nullptr;
  if (!top_sites) {
    OnMostVisited({});
    return;
  }
  // Runs at once when the list is loaded already.
  top_sites->GetMostVisitedURLs(base::BindOnce(
      &FloatingUrlBarShortcuts::OnMostVisited, weak_factory_.GetWeakPtr()));
}

void FloatingUrlBarShortcuts::OnMostVisited(
    const history::MostVisitedURLList& urls) {
  std::vector<Site> sites = GetPinnedSites();
  const std::optional<Site> page_to_add = GetPageToAdd(sites);

  // One tile a site: not your own sites again, nor ones pinned in the
  // sidebar.
  std::set<std::string> seen_hosts;
  for (const Site& site : sites) {
    seen_hosts.insert(std::string(site.url.host()));
  }
  TabStripModel* const tab_strip = browser_view_->browser()->GetTabStripModel();
  for (int i = 0; i < tab_strip->IndexOfFirstNonPinnedTab(); ++i) {
    seen_hosts.insert(std::string(
        tab_strip->GetWebContentsAt(i)->GetLastCommittedURL().host()));
  }
  for (const history::MostVisitedURL& site : urls) {
    if (sites.size() == kMaxTiles) {
      break;
    }
    if (site.url.SchemeIsHTTPOrHTTPS() &&
        seen_hosts.insert(std::string(site.url.host())).second) {
      sites.push_back({site.url, site.title, false});
    }
  }
  Rebuild(std::move(sites), page_to_add);
}

void FloatingUrlBarShortcuts::Rebuild(std::vector<Site> sites,
                                      std::optional<Site> page_to_add) {
  // The views go in this order: your sites, the +, the most visited.
  const size_t add_index =
      std::find_if(sites.begin(), sites.end(),
                   [](const Site& site) { return !site.pinned; }) -
      sites.begin();

  // Leave the row alone when nothing changed, so it doesn't flicker.
  const size_t count = sites.size() + (page_to_add ? 1 : 0);
  bool same = count == children().size();
  for (size_t i = 0, site = 0; same && i < count; ++i) {
    views::View* const child = children()[i];
    if (page_to_add && i == add_index) {
      const AddTile* const add = views::AsViewClass<AddTile>(child);
      same = add && add->url() == page_to_add->url;
      continue;
    }
    const Tile* const tile = views::AsViewClass<Tile>(child);
    same = tile && tile->url() == sites[site].url &&
           tile->pinned() == sites[site].pinned;
    ++site;
  }
  if (same) {
    return;
  }

  dragged_ = nullptr;
  favicon_tracker_.TryCancelAll();
  RemoveAllChildViews();
  favicon::FaviconService* const favicons =
      FaviconServiceFactory::GetForProfile(browser_view_->GetProfile(),
                                           ServiceAccessType::EXPLICIT_ACCESS);
  for (size_t i = 0; i <= sites.size(); ++i) {
    if (page_to_add && i == add_index) {
      AddChildView(std::make_unique<AddTile>(this, *page_to_add));
    }
    if (i == sites.size()) {
      break;
    }
    Tile* const tile = AddChildView(std::make_unique<Tile>(this, sites[i]));
    if (!favicons) {
      continue;
    }
    // From the favicon database only, as the tab strip's favicons are.
    favicons->GetFaviconImageForPageURL(
        tile->url(),
        base::BindOnce(
            [](base::WeakPtr<FloatingUrlBarShortcuts> row, GURL url,
               const favicon_base::FaviconImageResult& result) {
              if (!row || result.image.IsEmpty()) {
                return;
              }
              for (views::View* child : row->children()) {
                Tile* const tile = views::AsViewClass<Tile>(child);
                if (tile && tile->url() == url) {
                  tile->SetFavicon(*result.image.ToImageSkia());
                }
              }
            },
            weak_factory_.GetWeakPtr(), tile->url()),
        &favicon_tracker_);
  }
  InvalidateLayout();
  SchedulePaint();
  on_changed_.Run();
}

void FloatingUrlBarShortcuts::Keep(const GURL& url,
                                   const std::u16string& title) {
  std::vector<Site> sites = GetPinnedSites();
  if (sites.size() >= kMaxTiles) {
    return;
  }
  sites.push_back({url, title, true});
  SetPinnedSites(sites);
}

void FloatingUrlBarShortcuts::Remove(const GURL& url, bool pinned) {
  // Kept out of the most visited for good, as the new tab page's "Don't
  // show" is, so a site you removed doesn't come back on its own.
  if (scoped_refptr<history::TopSites> top_sites =
          TopSitesFactory::GetForProfile(browser_view_->GetProfile())) {
    top_sites->AddBlockedUrl(url);
  }
  if (pinned) {
    std::vector<Site> sites = GetPinnedSites();
    std::erase_if(sites, [&](const Site& site) { return site.url == url; });
    SetPinnedSites(sites);
  }
  Refresh();
}

void FloatingUrlBarShortcuts::Edit(const GURL& url) {
  std::u16string title;
  for (const Site& site : GetPinnedSites()) {
    if (site.url == url) {
      title = site.title;
    }
  }
  auto delegate = std::make_unique<EditShortcutDelegate>(base::BindOnce(
      [](base::WeakPtr<FloatingUrlBarShortcuts> row, GURL old_url,
         const GURL& new_url, const std::u16string& new_title) {
        if (!row) {
          return;
        }
        std::vector<Site> sites = row->GetPinnedSites();
        for (Site& site : sites) {
          if (site.url == old_url) {
            site.url = new_url;
            site.title = new_title;
          }
        }
        row->SetPinnedSites(sites);
      },
      weak_factory_.GetWeakPtr(), url));
  EditShortcutDelegate* const delegate_ptr = delegate.get();
  std::unique_ptr<ui::DialogModel> model =
      ui::DialogModel::Builder(std::move(delegate))
          .SetTitle(u"Edit shortcut")
          .AddTextfield(kShortcutNameField, u"Name", title)
          .AddTextfield(kShortcutUrlField, u"URL",
                        base::UTF8ToUTF16(url.spec()))
          .AddOkButton(base::BindOnce(&EditShortcutDelegate::OnAccepted,
                                      base::Unretained(delegate_ptr)),
                       ui::DialogModel::Button::Params().SetLabel(u"Save"))
          .AddCancelButton(base::DoNothing())
          .SetInitiallyFocusedField(kShortcutNameField)
          .Build();
  // The dialog is over the page, so the bar goes away first.
  views::Widget* const widget = browser_view_->GetWidget();
  on_close_.Run();
  constrained_window::ShowBrowserModal(std::move(model),
                                       widget->GetNativeWindow());
}

void FloatingUrlBarShortcuts::AddPage() {
  std::vector<Site> sites = GetPinnedSites();
  if (const std::optional<Site> page = GetPageToAdd(sites)) {
    sites.push_back(*page);
    SetPinnedSites(sites);
  }
}

void FloatingUrlBarShortcuts::ToggleMostVisited() {
  PrefService* const prefs = browser_view_->GetProfile()->GetPrefs();
  prefs->SetBoolean(kFloatingBarShortcutsMostVisitedPref,
                    !prefs->GetBoolean(kFloatingBarShortcutsMostVisitedPref));
}

void FloatingUrlBarShortcuts::DragTile(Tile* tile, int x) {
  dragged_ = tile;
  drag_x_ = x;
  // Your sites are the first children; the dragged one takes the slot under
  // the pointer among them.
  size_t pinned_count = 0;
  while (pinned_count < children().size()) {
    const Tile* const child =
        views::AsViewClass<Tile>(children()[pinned_count]);
    if (!child || !child->pinned()) {
      break;
    }
    ++pinned_count;
  }
  if (pinned_count == 0) {
    return;
  }
  const int slot = std::clamp<int>(
      (x - kFloatingRowInset) / (kTileSize + kTileSpacing), 0,
      static_cast<int>(pinned_count) - 1);
  if (GetIndexOf(tile) != static_cast<size_t>(slot)) {
    ReorderChildView(tile, slot);
  }
  InvalidateLayout();
}

void FloatingUrlBarShortcuts::EndDrag() {
  dragged_ = nullptr;
  InvalidateLayout();
  // Saves the new order, which the row shows already.
  const std::vector<Site> stored = GetPinnedSites();
  std::vector<Site> sites;
  for (views::View* child : children()) {
    const Tile* const tile = views::AsViewClass<Tile>(child);
    if (!tile || !tile->pinned()) {
      continue;
    }
    for (const Site& site : stored) {
      if (site.url == tile->url()) {
        sites.push_back(site);
        break;
      }
    }
  }
  if (sites.size() == stored.size()) {
    SetPinnedSites(sites);
  }
}

void FloatingUrlBarShortcuts::Layout(PassKey) {
  // Left to right from the box's edge, with a gap and a line between your
  // sites and the most visited. Tiles that don't fit the width are left out
  // rather than wrapped.
  divider_x_.reset();
  int x = kFloatingRowInset;
  bool after_yours = false;
  for (views::View* child : children()) {
    const Tile* const tile = views::AsViewClass<Tile>(child);
    const bool visited = tile && !tile->pinned();
    if (visited && after_yours && !divider_x_) {
      // x is past the last of yours and its spacing.
      divider_x_ = x - kTileSpacing + kGroupGap / 2;
      x += kGroupGap - kTileSpacing;
    }
    after_yours = after_yours || !visited;
    const bool fits = x + kTileSize <= width() - kFloatingRowInset;
    gfx::Rect bounds =
        fits ? gfx::Rect(x, 0, kTileSize, kTileSize) : gfx::Rect();
    // The dragged tile follows the pointer; its slot stays open.
    if (child == dragged_ && fits) {
      bounds.set_x(std::clamp(drag_x_ - kTileSize / 2, kFloatingRowInset,
                              width() - kFloatingRowInset - kTileSize));
    }
    child->SetBoundsRect(bounds);
    x += kTileSize + kTileSpacing;
  }
  if (divider_x_ && *divider_x_ >= width() - kFloatingRowInset) {
    divider_x_.reset();
  }
}

void FloatingUrlBarShortcuts::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  if (!divider_x_) {
    return;
  }
  canvas->FillRect(gfx::Rect(*divider_x_, (kTileSize - kDividerHeight) / 2, 1,
                             kDividerHeight),
                   GetFloatingOutline(IsDarkBox(this)));
}

BEGIN_METADATA(FloatingUrlBarShortcuts)
END_METADATA

}  // namespace rime
