// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// What the settings window shows: its panes, their groups and rows, and the
// links in its sidebar. Labels are keys of the settings WebUI's strings.
//
// Settings that don't apply to Rime are left out: Helium's rounded frame
// (Rime's page card replaces it), expand on hover (Rime's sidebar hides
// instead of collapsing) and the Compact and Dynamic layouts.

import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

export type PrefValue = boolean|number|string;
export type PrefGetter = (name: string) => PrefValue | undefined;
// Whether a row shows, or is disabled, given the current prefs.
export type Cond = (pref: PrefGetter) => boolean;

export type Row = {
  kind: 'toggle',
  pref: string,
  label: string,
  sub?: string,
  inverted?: boolean,
  indent?: boolean,
  when?: Cond,
  disabledWhen?: Cond,
  // A loadTimeData boolean with the pref's value at startup. When the pref
  // differs from it, the row offers to restart.
  restartFlag?: string,
}|{
  kind: 'select',
  pref: string,
  label: string,
  sub?: string,
  options: Array<[number | string, string]>,
  indent?: boolean,
  when?: Cond,
}|{
  kind: 'radio',
  pref: string,
  options: Array<[number, string]>,
  when?: Cond,
}|{
  kind: 'link',
  label: string,
  sub?: string,
  url: string,
  // Without a button, the whole row is the link.
  button?: string,
  indent?: boolean,
  when?: Cond,
}|{
  kind: 'custom',
  id: string,
  when?: Cond,
};

export interface Group {
  title?: string;
  intro?: string;
  rows: Row[];
}

export interface Pane {
  id: string;
  title: string;
  icon: string;
  groups: Group[];
  // The part of the full settings page with more of the same.
  more?: string;
}

export interface LinkItem {
  label: string;
  icon: string;
  url: string;
}

// helium.browser.layout: 0 is Horizontal, 2 Vertical. Helium's Compact (1)
// and Dynamic (3) open as Horizontal.
const isVertical: Cond = pref => pref('helium.browser.layout') === 2;
const isHorizontal: Cond = pref => !isVertical(pref);
const servicesOff: Cond = pref => pref('helium.services.enabled') === false;

const SETTINGS = 'chrome://settings';

export const PANES: Pane[] = [
  {
    id: 'general',
    title: 'rimeWindowPaneGeneral',
    icon: 'general',
    groups: [
      {
        title: 'defaultBrowser',
        rows: [{kind: 'custom', id: 'defaultBrowser'}],
      },
      {
        title: 'onStartup',
        rows: [
          {
            kind: 'radio',
            pref: 'session.restore_on_startup',
            options: [
              [5, 'onStartupOpenNewTab'],
              [1, 'onStartupContinue'],
              [4, 'onStartupOpenSpecific'],
            ],
          },
          {
            kind: 'link',
            label: 'rimeWindowStartupPages',
            url: `${SETTINGS}/onStartup`,
            button: 'rimeWindowStartupPagesButton',
            indent: true,
            when: pref => pref('session.restore_on_startup') === 4,
          },
          {
            kind: 'toggle',
            pref: 'launch_on_login.foreground.enabled',
            label: 'onStartupForegroundLaunchOnStartupLabel',
            sub: 'onStartupForegroundLaunchOnStartupSubLabel',
          },
        ],
      },
      {
        title: 'downloadsPageTitle',
        rows: [
          {kind: 'custom', id: 'downloadLocation'},
          {
            kind: 'toggle',
            pref: 'download.prompt_for_download',
            label: 'promptForDownload',
          },
          {
            kind: 'toggle',
            pref: 'rime.download_animation',
            label: 'rimeWindowDownloadAnimation',
            sub: 'rimeWindowDownloadAnimationDescription',
          },
        ],
      },
      {
        title: 'rimeWindowUpdatesHeader',
        rows: [
          {kind: 'custom', id: 'version'},
          {
            kind: 'toggle',
            pref: 'helium.services.browser_updates',
            label: 'rimeWindowUpdateCheck',
            sub: 'rimeWindowUpdateCheckDescription',
            disabledWhen: servicesOff,
          },
        ],
      },
    ],
  },
  {
    id: 'appearance',
    title: 'appearancePageTitle',
    icon: 'appearance',
    more: `${SETTINGS}/appearance`,
    groups: [
      {
        title: 'rimeWindowWindowHeader',
        rows: [
          {
            kind: 'select',
            pref: 'browser.theme.color_scheme2',
            label: 'rimeWindowMode',
            options: [
              [0, 'rimeWindowModeSystem'],
              [1, 'rimeWindowModeLight'],
              [2, 'rimeWindowModeDark'],
            ],
          },
          {
            kind: 'toggle',
            pref: 'helium.browser.native_frame_materials',
            label: 'nativeFrameMaterials',
            sub: 'nativeFrameMaterialsDescription',
            when: () => loadTimeData.getBoolean('rimeWindowTranslucentSupported'),
          },
          {
            kind: 'toggle',
            pref: 'rime.toasts_enabled',
            label: 'rimeWindowToasts',
            sub: 'rimeWindowToastsDescription',
          },
          {
            kind: 'link',
            label: 'themes',
            url: `${SETTINGS}/appearance`,
          },
        ],
      },
      {
        title: 'rimeWindowPagesHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'rime.adaptive_dark_mode.enabled',
            label: 'adaptiveDarkMode',
            sub: 'adaptiveDarkModeDescription',
          },
          {
            kind: 'select',
            pref: 'rime.adaptive_dark_mode.when',
            label: 'adaptiveDarkModeWhen',
            options: [
              [0, 'adaptiveDarkModeFollowSystem'],
              [1, 'adaptiveDarkModeAlways'],
            ],
            indent: true,
            when: pref => pref('rime.adaptive_dark_mode.enabled') === true,
          },
          {
            kind: 'select',
            pref: 'webkit.webprefs.default_font_size',
            label: 'fontSize',
            options: [
              [9, 'verySmall'],
              [12, 'small'],
              [16, 'medium'],
              [20, 'large'],
              [24, 'veryLarge'],
            ],
          },
          {kind: 'custom', id: 'zoom'},
          {
            kind: 'toggle',
            pref: 'helium.browser.show_zoom_indicator',
            label: 'showZoomIndicator',
          },
          {
            kind: 'link',
            label: 'rimeWindowFonts',
            url: `${SETTINGS}/fonts`,
          },
        ],
      },
    ],
  },
  {
    id: 'layout',
    title: 'layoutPageTitle',
    icon: 'layout',
    more: `${SETTINGS}/appearance`,
    groups: [
      {
        rows: [{kind: 'custom', id: 'layoutPicker'}],
      },
      {
        title: 'rimeWindowSidebarHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'helium.browser.vertical_right_aligned',
            label: 'rimeWindowSidebarRight',
            when: isVertical,
          },
          {
            kind: 'toggle',
            pref: 'helium.settings.behavior.vertical_collapse_shortcut',
            label: 'verticalCollapseShortcut',
            when: isVertical,
          },
        ],
      },
      {
        title: 'rimeWindowWindowHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'helium.browser.zen_mode',
            label: 'browserZenMode',
            sub: 'browserZenModeDescription',
          },
          {
            kind: 'toggle',
            pref: 'helium.browser.zen_mode_sidebar_pinned',
            label: 'rimeWindowFramelessPinSidebar',
            indent: true,
            when: pref =>
                pref('helium.browser.zen_mode') === true && isVertical(pref),
          },
          {
            kind: 'toggle',
            pref: 'helium.browser.zen_mode_top_chrome_pinned',
            label: 'rimeWindowFramelessPinToolbar',
            indent: true,
            when: pref => pref('helium.browser.zen_mode') === true,
          },
        ],
      },
      {
        title: 'rimeWindowAddressBarHeader',
        rows: [
          {
            kind: 'select',
            pref: 'rime.urlbar.float_mode',
            label: 'urlBarFloatMode',
            options: [
              [0, 'urlBarFloatModeWhenTyping'],
              [1, 'urlBarFloatModeAlways'],
              [2, 'urlBarFloatModeNormal'],
            ],
          },
          {
            kind: 'toggle',
            pref: 'rime.urlbar.float_new_tabs_horizontal',
            label: 'urlBarFloatNewTabsHorizontal',
            sub: 'urlBarFloatNewTabsHorizontalSublabel',
            indent: true,
            // Only "When opened from New Tab or the keyboard" in the
            // horizontal layout leaves the choice open.
            when: pref =>
                isHorizontal(pref) && pref('rime.urlbar.float_mode') === 0,
          },
          {
            kind: 'toggle',
            pref: 'rime.urlbar.shortcuts',
            label: 'rimeWindowUrlBarShortcuts',
            sub: 'rimeWindowUrlBarShortcutsDescription',
            indent: true,
            // Only the floating bar has them.
            when: pref => pref('rime.urlbar.float_mode') !== 2,
          },
          {
            kind: 'toggle',
            pref: 'rime.urlbar.shortcuts_most_visited',
            label: 'rimeWindowUrlBarShortcutsMostVisited',
            indent: true,
            when: pref => pref('rime.urlbar.float_mode') !== 2 &&
                pref('rime.urlbar.shortcuts') === true,
          },
          {
            kind: 'toggle',
            pref: 'helium.browser.minimal_location_bar',
            label: 'minimalLocationBar',
          },
          {
            kind: 'toggle',
            pref: 'helium.browser.centered_location_bar',
            label: 'centeredLocationBar',
          },
          {
            kind: 'toggle',
            pref: 'browser.show_home_button',
            label: 'showHomeButton',
          },
          {
            kind: 'link',
            label: 'rimeWindowToolbar',
            url: `${SETTINGS}/appearance`,
          },
        ],
      },
    ],
  },
  {
    id: 'tabs',
    title: 'rimeWindowPaneTabs',
    icon: 'tabs',
    more: `${SETTINGS}/appearance`,
    groups: [
      {
        title: 'rimeWindowTabsBehaviorHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'helium.browser.new_tab_next_to_active',
            label: 'openNewTabNextToActive',
          },
          {
            kind: 'toggle',
            pref: 'helium.browser.mru_tab_cycling',
            label: 'cycleTabsInMRUOrder',
          },
          {
            kind: 'toggle',
            pref: 'rime.tab_switcher_enabled',
            label: 'rimeWindowTabSwitcher',
            sub: 'rimeWindowTabSwitcherDescription',
          },
          {
            kind: 'toggle',
            pref: 'rime.tidy_tab_titles',
            label: 'rimeWindowTidyTitles',
            sub: 'rimeWindowTidyTitlesDescription',
          },
        ],
      },
      {
        title: 'rimeWindowSidebarTabsHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'rime.offscreen_tabs_pill',
            label: 'rimeWindowOffscreenTabsPill',
            sub: 'rimeWindowOffscreenTabsPillDescription',
            when: isVertical,
          },
          {
            kind: 'toggle',
            pref: 'rime.clear_tabs_button',
            label: 'rimeWindowClearTabs',
            sub: 'rimeWindowClearTabsDescription',
            when: isVertical,
          },
        ],
      },
      {
        title: 'rimeWindowTabCleanupHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'rime.tab_cleanup_enabled',
            label: 'rimeWindowTabCleanup',
            sub: 'rimeWindowTabCleanupDescription',
          },
          {
            kind: 'select',
            pref: 'rime.tab_cleanup_after',
            label: 'rimeWindowTabCleanupAfter',
            options: [
              [0, 'rimeWindowTabCleanup12Hours'],
              [1, 'rimeWindowTabCleanup1Day'],
              [2, 'rimeWindowTabCleanup1Week'],
            ],
            indent: true,
            when: pref => pref('rime.tab_cleanup_enabled') === true,
          },
          {
            kind: 'toggle',
            pref: 'rime.keep_app_sites_awake',
            label: 'rimeWindowKeepAppSitesAwake',
            sub: 'rimeWindowKeepAppSitesAwakeDescription',
          },
        ],
      },
      {
        title: 'rimeWindowSplitViewHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'browser.split_view_drag_and_drop_enabled',
            label: 'allowSplitViewDragAndDrop',
          },
          {
            kind: 'toggle',
            pref: 'rime.split_confirm_close',
            label: 'rimeWindowSplitConfirmClose',
            sub: 'rimeWindowSplitConfirmCloseDescription',
          },
          {
            kind: 'toggle',
            pref: 'rime.split_drag_merge',
            label: 'rimeWindowSplitDragMerge',
            sub: 'rimeWindowSplitDragMergeDescription',
            when: isVertical,
          },
        ],
      },
      {
        title: 'rimeWindowPinnedHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'helium.browser.persistent_pins',
            label: 'keepPins',
            sub: 'keepPinsDescription',
          },
          {
            kind: 'toggle',
            pref: 'rime.pinned_return_button',
            label: 'rimeWindowPinnedReturn',
            sub: 'rimeWindowPinnedReturnDescription',
          },
        ],
      },
      {
        title: 'rimeWindowTabGroupsHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'rime.saved_groups_shelf_enabled',
            label: 'rimeWindowSavedGroupsShelf',
            sub: 'rimeWindowSavedGroupsShelfDescription',
            // The shelf is part of the sidebar.
            when: isVertical,
          },
        ],
      },
      {
        title: 'rimeWindowHoverCardsHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'browser.hovercard.memory_usage_enabled',
            label: 'showHoverCardMemoryUsage',
          },
          {
            kind: 'toggle',
            pref: 'rime.hover_card_actions',
            label: 'rimeWindowHoverCardActions',
            sub: 'rimeWindowHoverCardActionsDescription',
          },
        ],
      },
      {
        rows: [
          {
            kind: 'link',
            label: 'performancePageTitle',
            sub: 'memorySaverModeLabel',
            url: `${SETTINGS}/performance`,
          },
        ],
      },
    ],
  },
  {
    id: 'links',
    title: 'rimeWindowPaneLinks',
    icon: 'links',
    groups: [
      {
        title: 'rimeWindowPeekHeader',
        intro: 'rimeWindowPeekIntro',
        rows: [
          {
            kind: 'toggle',
            pref: 'rime.peek_enabled',
            label: 'peek',
            sub: 'peekDescription',
          },
          {
            kind: 'select',
            pref: 'rime.peek_trigger',
            label: 'peekTrigger',
            options: [
              [0, 'peekTriggerAlt'],
              [1, 'peekTriggerCtrl'],
              [2, 'peekTriggerShift'],
            ],
            indent: true,
            when: pref => pref('rime.peek_enabled') === true,
          },
        ],
      },
      {
        title: 'rimeWindowLittleRimeHeader',
        intro: 'rimeWindowLittleRimeIntro',
        rows: [
          {
            kind: 'toggle',
            pref: 'rime.little_rime_enabled',
            label: 'littleRime',
            sub: 'littleRimeDescription',
          },
        ],
      },
    ],
  },
  {
    id: 'search',
    title: 'rimeWindowPaneSearch',
    icon: 'search',
    more: `${SETTINGS}/search`,
    groups: [
      {
        rows: [
          {kind: 'custom', id: 'searchEngine'},
          {
            kind: 'toggle',
            pref: 'search.suggest_enabled',
            label: 'searchSuggestPref',
            sub: 'searchSuggestPrefDesc',
          },
          {
            kind: 'toggle',
            pref: 'helium.services.bangs',
            label: 'heliumBangsToggle',
            sub: 'heliumBangsToggleDescription',
            disabledWhen: servicesOff,
          },
          {
            kind: 'link',
            label: 'rimeWindowManageSearchEngines',
            url: `${SETTINGS}/searchEngines`,
          },
        ],
      },
    ],
  },
  {
    id: 'advanced',
    title: 'rimeWindowPaneAdvanced',
    icon: 'advanced',
    more: `${SETTINGS}/system`,
    groups: [
      {
        title: 'rimeWindowBrowsingHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'helium.settings.a11y.copy_page_url_shortcut',
            label: 'copyPageUrlShortcut',
          },
          {
            kind: 'toggle',
            pref: 'helium.browser.shift_right_click_context_menu',
            label: 'shiftRightClickContextMenu',
          },
          {
            kind: 'toggle',
            pref: 'browser.enable_spellchecking',
            label: 'spellCheckTitle',
          },
          {
            kind: 'link',
            label: 'rimeWindowLanguages',
            url: `${SETTINGS}/languages`,
          },
          {
            kind: 'link',
            label: 'shortcutsPageTitle',
            url: `${SETTINGS}/system/shortcuts`,
          },
        ],
      },
      {
        title: 'rimeWindowSystemHeader',
        rows: [
          {
            kind: 'toggle',
            pref: 'hardware_acceleration_mode.enabled',
            label: 'hardwareAccelerationLabel',
            restartFlag: 'hardwareAccelerationEnabledAtStartup',
          },
          {
            kind: 'toggle',
            pref: 'background_mode.enabled',
            label: 'backgroundAppsLabel',
          },
          {
            kind: 'link',
            label: 'a11yPageTitle',
            url: `${SETTINGS}/accessibility`,
          },
        ],
      },
    ],
  },
];

export const SIDEBAR_LINKS: LinkItem[] = [
  {label: 'rimeWindowPrivacy', icon: 'privacy', url: `${SETTINGS}/privacy`},
  {
    label: 'rimeWindowServices',
    icon: 'services',
    url: `${SETTINGS}/privacy/services`,
  },
  // Helium has no Autofill section in settings; passwords have a page of
  // their own.
  {label: 'rimeWindowPasswords', icon: 'passwords', url: 'chrome://password-manager'},
  {
    label: 'rimeWindowSiteSettings',
    icon: 'siteSettings',
    url: `${SETTINGS}/content`,
  },
  {
    label: 'rimeWindowExtensions',
    icon: 'extensions',
    url: 'chrome://extensions',
  },
];

export const SIDEBAR_END_LINKS: LinkItem[] = [
  {label: 'rimeWindowAllSettings', icon: 'allSettings', url: SETTINGS},
  {label: 'rimeWindowAbout', icon: 'about', url: `${SETTINGS}/help`},
];
