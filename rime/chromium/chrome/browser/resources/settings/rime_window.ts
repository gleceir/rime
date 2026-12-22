// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Rime's settings window: the settings most people change, in panes, with
// links to the full settings page for the rest, as in Zen's settings window.
// See chrome/browser/ui/rime/settings_window.h. It is a second entry point of
// the settings WebUI, so it has the same handlers and strings, and it reads
// and writes prefs through chrome.settingsPrivate as the full page does.

import '/strings.m.js';

import {addWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

import {PANES, SIDEBAR_END_LINKS, SIDEBAR_LINKS} from './rime_window_panes.js';
import type {Cond, Group, LinkItem, Pane, Row} from './rime_window_panes.js';
import {ICONS} from './rime_window_icons.js';

type PrefObject = chrome.settingsPrivate.PrefObject;
type PrefValue = boolean|number|string;

// Prefs, kept current from chrome.settingsPrivate.

const prefs = new Map<string, PrefObject>();

function pref(name: string): PrefValue|undefined {
  return prefs.get(name)?.value as PrefValue | undefined;
}

function isLocked(name: string): boolean {
  const object = prefs.get(name);
  return !!object &&
      (object.enforcement === chrome.settingsPrivate.Enforcement.ENFORCED ||
       !!object.userControlDisabled);
}

function setPref(name: string, value: PrefValue) {
  const object = prefs.get(name);
  if (object) {
    object.value = value;
  }
  chrome.settingsPrivate.setPref(name, value);
  refresh();
}

// Strings.

function t(key: string): string {
  return loadTimeData.valueExists(key) ? loadTimeData.getString(key) : '';
}

function flag(key: string): boolean {
  return loadTimeData.valueExists(key) && loadTimeData.getBoolean(key);
}

function openInTab(url: string) {
  chrome.send('rimeSettingsWindowOpenInTab', [url]);
}

// DOM helpers.

function el<K extends keyof HTMLElementTagNameMap>(
    tag: K, className = '', text = ''): HTMLElementTagNameMap[K] {
  const element = document.createElement(tag);
  if (className) {
    element.className = className;
  }
  if (text) {
    element.textContent = text;
  }
  return element;
}

function icon(name: string, className = 'icon'): SVGSVGElement {
  const ns = 'http://www.w3.org/2000/svg';
  const svg = document.createElementNS(ns, 'svg');
  svg.setAttribute('class', className);
  svg.setAttribute('viewBox', '0 0 16 16');
  svg.setAttribute('aria-hidden', 'true');
  const path = document.createElementNS(ns, 'path');
  path.setAttribute('d', ICONS[name] || '');
  svg.appendChild(path);
  return svg;
}

function makeText(label: string, sub?: string): HTMLElement {
  const text = el('div', 'text');
  text.appendChild(el('div', 'label', label));
  if (sub) {
    text.appendChild(el('div', 'sub', sub));
  }
  return text;
}

function makeButton(label: string, onClick: () => void, primary = false) {
  const button = el('button', primary ? 'button primary' : 'button', label);
  button.addEventListener('click', onClick);
  return button;
}

function makeSelect(
    label: string, options: Array<[PrefValue, string]>,
    onChange: (value: string) => void): HTMLSelectElement {
  const select = el('select');
  select.setAttribute('aria-label', label);
  for (const [value, name] of options) {
    const option = el('option', '', name);
    option.value = String(value);
    select.appendChild(option);
  }
  select.addEventListener('change', () => onChange(select.value));
  return select;
}

// Rows. Each knows its search text and how to show the current state.

interface RenderedRow {
  element: HTMLElement;
  pane: string;
  searchText: string;
  when?: Cond;
  // Whether the row can show at all, e.g. its pref exists.
  available: () => boolean;
  update: () => void;
}

const rows: RenderedRow[] = [];
const groups: Array<{element: HTMLElement, rows: RenderedRow[], pane: string}> =
    [];

function prefAvailable(name: string) {
  return () => prefs.has(name);
}

function renderToggle(row: Extract<Row, {kind: 'toggle'}>): RenderedRow {
  const label = t(row.label);
  const sub = row.sub ? t(row.sub) : '';
  const element = el('div', 'row');
  const text = makeText(label, sub);
  element.appendChild(text);
  const note =
      row.restartFlag ? el('div', 'sub note', t('rimeWindowRestartNote')) :
                        null;
  if (note) {
    text.appendChild(note);
  }
  const restart = row.restartFlag ?
      makeButton(t('rimeWindowRestart'), () => chrome.send('restart')) :
      null;
  if (restart) {
    element.appendChild(restart);
  }
  const toggle = el('button', 'switch');
  toggle.setAttribute('role', 'switch');
  toggle.setAttribute('aria-label', label);
  element.appendChild(toggle);
  const checked = () => {
    const value = pref(row.pref) === true;
    return row.inverted ? !value : value;
  };
  toggle.addEventListener('click', () => {
    const on = !checked();
    setPref(row.pref, row.inverted ? !on : on);
  });
  // The text toggles it too, as a label would.
  text.addEventListener('click', () => toggle.click());
  return {
    element,
    pane: '',
    searchText: `${label} ${sub}`,
    when: row.when,
    available: prefAvailable(row.pref),
    update: () => {
      toggle.setAttribute('aria-checked', String(checked()));
      toggle.disabled = isLocked(row.pref) || !!row.disabledWhen?.(pref);
      if (note && restart && row.restartFlag) {
        const changed = pref(row.pref) !== flag(row.restartFlag);
        note.hidden = !changed;
        restart.hidden = !changed;
      }
    },
  };
}

function renderSelect(row: Extract<Row, {kind: 'select'}>): RenderedRow {
  const label = t(row.label);
  const sub = row.sub ? t(row.sub) : '';
  const element = el('div', 'row');
  element.appendChild(makeText(label, sub));
  const options = row.options.map(
      ([value, key]): [PrefValue, string] => [value, t(key)]);
  const select = makeSelect(label, options, value => {
    const current = pref(row.pref);
    setPref(row.pref, typeof current === 'number' ? Number(value) : value);
  });
  element.appendChild(select);
  return {
    element,
    pane: '',
    searchText: `${label} ${sub} ${options.map(o => o[1]).join(' ')}`,
    when: row.when,
    available: prefAvailable(row.pref),
    update: () => {
      select.value = String(pref(row.pref));
      select.disabled = isLocked(row.pref);
    },
  };
}

function renderRadio(row: Extract<Row, {kind: 'radio'}>): RenderedRow {
  const element = el('div');
  element.setAttribute('role', 'radiogroup');
  const buttons: Array<[HTMLButtonElement, number]> = [];
  for (const [value, key] of row.options) {
    const button = el('button', 'radio');
    button.setAttribute('role', 'radio');
    button.appendChild(el('span', 'dot'));
    button.appendChild(el('span', '', t(key)));
    button.addEventListener('click', () => setPref(row.pref, value));
    element.appendChild(button);
    buttons.push([button, value]);
  }
  return {
    element,
    pane: '',
    searchText: row.options.map(([, key]) => t(key)).join(' '),
    when: row.when,
    available: prefAvailable(row.pref),
    update: () => {
      const locked = isLocked(row.pref);
      for (const [button, value] of buttons) {
        button.setAttribute('aria-checked', String(pref(row.pref) === value));
        button.disabled = locked;
      }
    },
  };
}

function renderLink(row: Extract<Row, {kind: 'link'}>): RenderedRow {
  const label = t(row.label);
  const sub = row.sub ? t(row.sub) : '';
  const element = el('div', 'row');
  element.appendChild(makeText(label, sub));
  if (row.button) {
    element.appendChild(makeButton(t(row.button), () => openInTab(row.url)));
  } else {
    // The whole row opens the page.
    element.classList.add('clickable');
    element.setAttribute('role', 'link');
    element.tabIndex = 0;
    element.title = t('rimeWindowOpensInTab');
    element.appendChild(icon('openExternal', 'icon chevron'));
    element.addEventListener('click', () => openInTab(row.url));
    element.addEventListener('keydown', event => {
      if (event.key === 'Enter' || event.key === ' ') {
        event.preventDefault();
        openInTab(row.url);
      }
    });
  }
  return {
    element,
    pane: '',
    searchText: `${label} ${sub}`,
    when: row.when,
    available: () => true,
    update: () => {},
  };
}

// Custom rows.

function renderDefaultBrowser(): RenderedRow {
  interface DefaultBrowserInfo {
    canBeDefault: boolean;
    isDefault: boolean;
    isDisabledByPolicy: boolean;
    isUnknownError: boolean;
  }
  const element = el('div', 'row');
  const label = el('div', 'label');
  const text = el('div', 'text');
  text.appendChild(label);
  element.appendChild(text);
  const button = makeButton(
      t('defaultBrowserMakeDefaultButton'),
      () => chrome.send('setAsDefaultBrowser', [false]), true);
  element.appendChild(button);
  let info: DefaultBrowserInfo|null = null;
  const show = (newInfo: DefaultBrowserInfo) => {
    info = newInfo;
    if (info.isDefault) {
      label.textContent = t('rimeWindowDefaultBrowserIsDefault');
    } else if (info.canBeDefault && !info.isDisabledByPolicy) {
      label.textContent = t('rimeWindowDefaultBrowserNotDefault');
    } else {
      label.textContent = t(
          info.isUnknownError ? 'defaultBrowserError' :
                                'defaultBrowserSecondary');
    }
    button.hidden =
        info.isDefault || !info.canBeDefault || info.isDisabledByPolicy;
    refresh();
  };
  addWebUiListener('browser-default-state-changed', show);
  sendWithPromise<DefaultBrowserInfo>('requestDefaultBrowserState')
      .then(show);
  return {
    element,
    pane: '',
    searchText: `${t('defaultBrowser')} ${t('defaultBrowserMakeDefault')}`,
    available: () => info !== null,
    update: () => {},
  };
}

function renderDownloadLocation(): RenderedRow {
  const name = 'download.default_directory';
  const element = el('div', 'row');
  const sub = el('div', 'sub');
  const text = makeText(t('downloadLocation'));
  text.appendChild(sub);
  element.appendChild(text);
  const button = makeButton(
      t('changeDownloadLocation'), () => chrome.send('selectDownloadLocation'));
  element.appendChild(button);
  chrome.send('initializeDownloads');
  return {
    element,
    pane: '',
    searchText: `${t('downloadsPageTitle')} ${t('downloadLocation')}`,
    available: prefAvailable(name),
    update: () => {
      sub.textContent = String(pref(name) ?? '');
      button.disabled = isLocked(name);
    },
  };
}

function renderVersion(): RenderedRow {
  const element = el('div', 'row');
  element.appendChild(
      makeText(t('rimeWindowVersion'), t('aboutBrowserVersion')));
  element.appendChild(makeButton(
      t('rimeWindowAbout'), () => openInTab('chrome://settings/help')));
  return {
    element,
    pane: '',
    searchText: `${t('rimeWindowVersion')} ${t('rimeWindowAbout')}`,
    available: () => true,
    update: () => {},
  };
}

function renderZoom(): RenderedRow {
  const label = t('pageZoom');
  const element = el('div', 'row');
  element.appendChild(makeText(label));
  const levels: number[] =
      JSON.parse(loadTimeData.getString('presetZoomFactors'));
  const select = makeSelect(
      label,
      levels.map(
          (level): [PrefValue, string] =>
              [String(level), `${Math.round(level * 100)}%`]),
      value => chrome.settingsPrivate.setDefaultZoom(Number(value)));
  element.appendChild(select);
  const update = () => {
    chrome.settingsPrivate.getDefaultZoom().then(zoom => {
      // The stored zoom is rounded; pick the closest preset.
      let best = levels[0];
      for (const level of levels) {
        if (Math.abs(level - zoom) < Math.abs(best - zoom)) {
          best = level;
        }
      }
      select.value = String(best);
    });
  };
  return {
    element,
    pane: '',
    searchText: label,
    available: () => true,
    update,
  };
}

function renderSearchEngine(): RenderedRow {
  interface SearchEngine {
    canBeDefault: boolean;
    default: boolean;
    id: string;
    name: string;
  }
  interface SearchEnginesInfo {
    defaults: SearchEngine[];
    actives: SearchEngine[];
    others: SearchEngine[];
  }
  const label = t('rimeWindowSearchEngine');
  const element = el('div', 'row');
  element.appendChild(makeText(label));
  const select = makeSelect(label, [], value => {
    // The id is the handler's own string, such as "db:5" or "prepop:1". 1 is
    // ChoiceMadeLocation::kSearchSettings, the only location the handler
    // accepts for every kind of id.
    chrome.send('setDefaultSearchEngine', [value, 1, null]);
  });
  element.appendChild(select);
  let loaded = false;
  const show = (info: SearchEnginesInfo) => {
    loaded = true;
    select.textContent = '';
    const seen = new Set<string>();
    for (const engine of [...info.defaults, ...info.actives]) {
      if (seen.has(engine.id) || (!engine.canBeDefault && !engine.default)) {
        continue;
      }
      seen.add(engine.id);
      const option = el('option', '', engine.name);
      option.value = engine.id;
      option.selected = engine.default;
      select.appendChild(option);
    }
    refresh();
  };
  // With chrome://flags/#search-settings-update on, the handler refuses
  // getSearchEnginesList with a CHECK and sends engines in another shape, so
  // the row stays hidden and Search engine settings has the choice.
  if (!flag('searchSettingsUpdate')) {
    addWebUiListener('search-engines-changed', show);
    sendWithPromise<SearchEnginesInfo>('getSearchEnginesList').then(show);
  }
  return {
    element,
    pane: '',
    searchText: `${label} ${t('searchPageTitle')}`,
    available: () => loaded,
    update: () => {},
  };
}

function renderLayoutPicker(): RenderedRow {
  const name = 'helium.browser.layout';
  const element = el('div', 'layouts');
  element.setAttribute('role', 'radiogroup');
  element.setAttribute('aria-label', t('browserLayout'));
  const options: Array<[number, string, string]> = [
    [0, 'browserLayoutClassic', 'horizontal'],
    [2, 'browserLayoutVertical', 'vertical'],
  ];
  const buttons: Array<[HTMLButtonElement, number]> = [];
  for (const [value, key, preview] of options) {
    const button = el('button', 'layout');
    button.setAttribute('role', 'radio');
    const box = el('div', `preview ${preview}`);
    const strip = el('div', 'strip');
    for (let i = 0; i < 3; i++) {
      strip.appendChild(el('i'));
    }
    box.appendChild(strip);
    box.appendChild(el('div', 'page'));
    button.appendChild(box);
    button.appendChild(el('span', '', t(key)));
    button.addEventListener('click', () => setPref(name, value));
    element.appendChild(button);
    buttons.push([button, value]);
  }
  return {
    element,
    pane: '',
    searchText: `${t('browserLayout')} ${t('browserLayoutClassic')} ${
        t('browserLayoutVertical')}`,
    available: prefAvailable(name),
    update: () => {
      // Helium's Compact and Dynamic layouts open as Horizontal in Rime.
      const current = pref(name) === 2 ? 2 : 0;
      const locked = isLocked(name);
      for (const [button, value] of buttons) {
        button.setAttribute('aria-checked', String(current === value));
        button.disabled = locked;
      }
    },
  };
}

const CUSTOM_ROWS: Record<string, () => RenderedRow> = {
  defaultBrowser: renderDefaultBrowser,
  downloadLocation: renderDownloadLocation,
  version: renderVersion,
  zoom: renderZoom,
  searchEngine: renderSearchEngine,
  layoutPicker: renderLayoutPicker,
};

function renderRow(row: Row): RenderedRow {
  switch (row.kind) {
    case 'toggle':
      return renderToggle(row);
    case 'select':
      return renderSelect(row);
    case 'radio':
      return renderRadio(row);
    case 'link':
      return renderLink(row);
    case 'custom': {
      const rendered = CUSTOM_ROWS[row.id]();
      rendered.when = row.when;
      return rendered;
    }
  }
}

function renderGroup(group: Group, paneId: string): HTMLElement {
  const element = el('section', 'group');
  if (group.title) {
    element.appendChild(el('h2', '', t(group.title)));
  }
  if (group.intro) {
    element.appendChild(el('p', 'intro', t(group.intro)));
  }
  const box = el('div', 'box');
  element.appendChild(box);
  const groupRows: RenderedRow[] = [];
  for (const row of group.rows) {
    const rendered = renderRow(row);
    rendered.pane = paneId;
    if (row.kind !== 'radio' && row.kind !== 'custom' && row.indent) {
      rendered.element.classList.add('indent');
    }
    // Groups and intros are found by their own words too.
    rendered.searchText =
        `${rendered.searchText} ${group.title ? t(group.title) : ''}`;
    box.appendChild(rendered.element);
    rows.push(rendered);
    groupRows.push(rendered);
  }
  groups.push({element, rows: groupRows, pane: paneId});
  return element;
}

// Panes and the sidebar.

const paneElements = new Map<string, HTMLElement>();
const paneHeadings = new Map<string, HTMLElement>();
const navButtons = new Map<string, HTMLButtonElement>();
let currentPane = '';

function renderPane(pane: Pane): HTMLElement {
  const element = el('div', 'pane');
  element.setAttribute('role', 'tabpanel');
  element.id = `pane-${pane.id}`;
  // Shown above the pane's groups in search results only.
  const heading = el('h2', 'pane-heading', t(pane.title));
  element.appendChild(heading);
  paneHeadings.set(pane.id, heading);
  for (const group of pane.groups) {
    element.appendChild(renderGroup(group, pane.id));
  }
  if (pane.more) {
    const more = el('button', 'more');
    more.appendChild(el('span', '', t('rimeWindowMoreSettings')));
    more.appendChild(icon('openExternal'));
    more.title = t('rimeWindowOpensInTab');
    const url = pane.more;
    more.addEventListener('click', () => openInTab(url));
    element.appendChild(more);
  }
  return element;
}

function renderNav(
    container: HTMLElement, label: string, iconName: string,
    onClick: () => void, external: boolean): HTMLButtonElement {
  const button = el('button', 'nav');
  button.appendChild(icon(iconName));
  button.appendChild(el('span', '', label));
  if (external) {
    button.appendChild(icon('openExternal', 'icon external'));
    button.title = t('rimeWindowOpensInTab');
  }
  button.addEventListener('click', onClick);
  container.appendChild(button);
  return button;
}

function renderLinks(container: HTMLElement, links: LinkItem[]) {
  for (const link of links) {
    renderNav(
        container, t(link.label), link.icon, () => openInTab(link.url), true);
  }
}

function showPane(id: string) {
  if (!paneElements.has(id)) {
    id = PANES[0].id;
  }
  clearFilter();
  currentPane = id;
  for (const [paneId, element] of paneElements) {
    element.hidden = paneId !== id;
  }
  for (const [paneId, button] of navButtons) {
    button.setAttribute('aria-selected', String(paneId === id));
    button.tabIndex = paneId === id ? 0 : -1;
  }
  for (const heading of paneHeadings.values()) {
    heading.hidden = true;
  }
  const pane = PANES.find(p => p.id === id)!;
  document.getElementById('paneTitle')!.textContent = t(pane.title);
  document.title = `${t(pane.title)} - ${t('settings')}`;
  document.getElementById('main')!.scrollTop = 0;
  try {
    localStorage.setItem('rimeWindowPane', id);
  } catch (e) {
    // Storage can be unavailable; the window then opens on General.
  }
  if (location.hash.slice(1) !== id) {
    // With the page's <base href="chrome://settings">, a bare "#id" would
    // become chrome://settings/#id, which reloads as the full settings page.
    history.replaceState(null, '', `${location.pathname}#${id}`);
  }
  refresh();
}

// The search box: matching rows from every pane, under their panes' names.

let filterText = '';

function clearFilter() {
  const input = document.getElementById('filter') as HTMLInputElement;
  if (input.value) {
    input.value = '';
  }
  filterText = '';
}

function applyFilter(text: string) {
  filterText = text.trim().toLowerCase();
  if (!filterText) {
    showPane(currentPane);
    return;
  }
  for (const element of paneElements.values()) {
    element.hidden = false;
  }
  for (const button of navButtons.values()) {
    button.setAttribute('aria-selected', 'false');
  }
  document.getElementById('paneTitle')!.textContent = t('searchPrompt');
  refresh();
}

function matches(row: RenderedRow) {
  return !filterText || row.searchText.toLowerCase().includes(filterText);
}

// Shows each row, group and pane as the prefs and the search box say.
function refresh() {
  for (const row of rows) {
    row.update();
    const shown = row.available() && (!row.when || row.when(pref));
    row.element.hidden = !shown || !matches(row);
  }
  const shownPanes = new Set<string>();
  for (const group of groups) {
    let first = true;
    for (const row of group.rows) {
      if (!row.element.hidden) {
        row.element.classList.toggle('divided', !first);
        first = false;
      }
    }
    group.element.hidden = first;
    if (!first) {
      shownPanes.add(group.pane);
    }
  }
  if (filterText) {
    for (const [id, element] of paneElements) {
      element.hidden = !shownPanes.has(id);
      paneHeadings.get(id)!.hidden = false;
      const more = element.querySelector<HTMLElement>('.more');
      if (more) {
        more.hidden = true;
      }
    }
  } else {
    for (const element of paneElements.values()) {
      const more = element.querySelector<HTMLElement>('.more');
      if (more) {
        more.hidden = false;
      }
    }
  }
  document.getElementById('filterEmpty')!.hidden =
      !filterText || shownPanes.size > 0;
}

// Start.

function init() {
  document.getElementById('filterIcon')!.replaceWith(icon('search'));

  const navList = document.getElementById('panes')!;
  const content = document.getElementById('panesContent')!;
  for (const pane of PANES) {
    const button =
        renderNav(navList, t(pane.title), pane.icon, () => showPane(pane.id),
                  false);
    button.setAttribute('role', 'tab');
    button.setAttribute('aria-controls', `pane-${pane.id}`);
    navButtons.set(pane.id, button);
    const element = renderPane(pane);
    paneElements.set(pane.id, element);
    content.appendChild(element);
  }
  navList.addEventListener('keydown', event => {
    const offset = ({ArrowDown: 1, ArrowUp: -1} as Record<string, number>)[
        event.key];
    if (!offset) {
      return;
    }
    const ids = PANES.map(p => p.id);
    const next = ids[ids.indexOf(currentPane) + offset];
    if (next) {
      event.preventDefault();
      showPane(next);
      navButtons.get(next)!.focus();
    }
  });
  renderLinks(document.getElementById('links')!, SIDEBAR_LINKS);
  renderLinks(document.getElementById('sidebarEnd')!, SIDEBAR_END_LINKS);

  const input = document.getElementById('filter') as HTMLInputElement;
  input.addEventListener('input', () => applyFilter(input.value));
  input.addEventListener('keydown', event => {
    if (event.key === 'Escape' && input.value) {
      event.preventDefault();
      clearFilter();
      showPane(currentPane);
    }
  });
  document.getElementById('filterMore')!.addEventListener('click', () => {
    openInTab(`chrome://settings/?search=${
        encodeURIComponent(input.value.trim())}`);
  });

  window.addEventListener('hashchange', () => showPane(location.hash.slice(1)));

  chrome.settingsPrivate.onPrefsChanged.addListener(changed => {
    for (const object of changed) {
      prefs.set(object.key, object);
    }
    refresh();
  });
  chrome.settingsPrivate.getAllPrefs().then(all => {
    for (const object of all) {
      prefs.set(object.key, object);
    }
    let stored = '';
    try {
      stored = localStorage.getItem('rimeWindowPane') || '';
    } catch (e) {
      // As above.
    }
    showPane(location.hash.slice(1) || stored);
    input.focus();
  });
}

// The settings bundle carries this module, so it is loaded by the full
// settings page too, which it leaves alone.
if (location.pathname === '/rime_window.html') {
  init();
}
