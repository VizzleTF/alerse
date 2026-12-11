// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The settings window's sidebar, shared by Alerse's settings pages
// (chrome://alerse-settings, -links, -shortcuts, -sync, -boost, -import) and
// served to each as settings_nav.css and settings_nav.js: the sections, and a
// search over every setting that names the page and the place on it.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_COMMON_ALERSE_SETTINGS_NAV_INC_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_COMMON_ALERSE_SETTINGS_NAV_INC_

inline constexpr char kAlerseSettingsNavCss[] = R"CSS(
body.with-nav {
  display: grid;
  grid-template-columns: 232px minmax(0, 1fr);
  min-height: 100vh;
}
body.with-nav > main { margin: 0; max-width: 40rem; padding: 40px 32px; }
.settings-nav {
  position: sticky;
  top: 0;
  align-self: start;
  height: 100vh;
  box-sizing: border-box;
  overflow-y: auto;
  padding: 24px 12px;
  background: var(--bg);
  display: flex;
  flex-direction: column;
  gap: 12px;
}
.settings-nav .title { font: var(--t-title2); padding: 0 12px; }
.settings-nav input[type=search] { width: 100%; box-sizing: border-box; }
.settings-nav ul { list-style: none; margin: 0; padding: 0; display: grid; gap: 2px; }
.settings-nav a {
  display: flex;
  justify-content: space-between;
  gap: 8px;
  padding: 7px 12px;
  border-radius: var(--r-btn);
  color: inherit;
  text-decoration: none;
}
.settings-nav a:hover { background: var(--hover); }
.settings-nav a {
  transition: background-color var(--m-fast) var(--ease-out),
    transform var(--m-fast) var(--ease-out);
}
.settings-nav .hit {
  transition: opacity var(--m-fast) var(--ease-out),
    translate var(--m-fast) var(--ease-out);
  @starting-style { opacity: 0; translate: 0 -2px; }
}
@media (prefers-reduced-motion: no-preference) {
  .settings-nav a:active { transform: scale(.98); }
}
.settings-nav a[aria-current=page] {
  background: var(--surface);
  font-weight: 600;
}
.settings-nav .outside::after {
  content: "";
  flex: none;
  align-self: center;
  width: 9px;
  height: 9px;
  background: var(--muted);
  mask: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 9 9' fill='none' stroke='black' stroke-width='1.5' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M2 7l5-5M3 2h4v4'/%3E%3C/svg%3E") center / contain no-repeat;
}
.settings-nav .group { color: var(--muted); font: var(--t-caption);
  text-transform: uppercase; letter-spacing: .07em; padding: 10px 12px 2px; }
.settings-nav .hit small { color: var(--muted); display: block; font-size: 12px; }
.settings-nav .hit a { display: block; }
.settings-nav .none { color: var(--muted); padding: 7px 12px; }
/* The place a search hit points at. */
.found { animation: found 1.6s ease-out; }
@keyframes found {
  from { box-shadow: 0 0 0 3px var(--accent); }
  to { box-shadow: 0 0 0 3px transparent; }
}
@media (max-width: 40rem) {
  body.with-nav { grid-template-columns: 1fr; }
  .settings-nav { position: static; height: auto; }
}
@media print { .settings-nav { display: none; } body.with-nav { display: block; } }
)CSS";

inline constexpr char kAlerseSettingsNavJs[] = R"JS(
const isMac = navigator.userAgent.includes('Mac OS');

// The sections, in the order of Arc's settings window.
const SECTIONS = [
  {name: 'General', url: 'chrome://alerse-settings/'},
  {name: 'Link routing', url: 'chrome://alerse-links/'},
  {name: 'Keyboard shortcuts', url: 'chrome://alerse-shortcuts/'},
  {name: 'Sync', url: 'chrome://alerse-sync/'},
  {name: 'Boosts', url: 'chrome://alerse-boost/'},
  {name: 'Import', url: 'chrome://alerse-import/'},
];
const MORE = [
  {name: 'Extensions', url: 'chrome://extensions/'},
  {name: 'Passwords', url: 'chrome://password-manager/'},
  {name: 'All Chromium settings', url: 'chrome://settings/'},
];

// Every setting the search finds: its name, other words people use for it,
// and where it is.
const SETTINGS = [
  ['Search engine', 'default search duckduckgo google bing brave startpage ecosia qwant', 'chrome://alerse-settings/#search'],
  ['Light or dark', 'theme appearance dark mode light mode color scheme', 'chrome://alerse-settings/#appearance'],
  ['Peek', 'preview link shift click open over page', 'chrome://alerse-settings/#links'],
  ['Agents', 'ai claude mcp agent socket', 'chrome://alerse-settings/#agents'],
  ['Little window', 'little arc mini window links from other apps', 'chrome://alerse-settings/#links'],
  ['Chrome Web Store', 'extensions store install updates', 'chrome://alerse-settings/#extensions'],
  ['Default browser', 'make default open links', 'chrome://alerse-settings/#default'],
  ['Updates', 'new version release check for updates', 'chrome://alerse-settings/#updates'],
  ['Beta updates', 'pre-release channel beta', 'chrome://alerse-settings/#updates'],
  ['Clear browsing data', 'history cookies cache delete privacy', 'chrome://settings/clearBrowserData'],
  ['Site permissions', 'camera microphone location notifications pop-ups site settings', 'chrome://settings/content'],
  ['Passwords', 'password manager passkeys logins', 'chrome://password-manager/'],
  ['Link routing', 'route links spaces from other apps air traffic control', 'chrome://alerse-links/'],
  ['Google account', 'gmail calendar docs drive meet authuser default account space email', 'chrome://alerse-links/#google-account'],
  ['Keyboard shortcuts', 'keys hotkeys shortcuts', 'chrome://alerse-shortcuts/'],
  ['Sync', 'sync devices account 24 words server end-to-end encryption', 'chrome://alerse-sync/'],
  ['Boosts', 'site style css zap dark font', 'chrome://alerse-boost/'],
  ['Import from another browser', 'arc chrome edge brave vivaldi opera bookmarks import', 'chrome://alerse-import/'],
  ['Extensions', 'add-ons manage extensions', 'chrome://extensions/'],
  ['Downloads', 'download folder ask where to save', 'chrome://settings/downloads'],
  ['Languages', 'language spell check translate', 'chrome://settings/languages'],
  ['On startup', 'startup continue session pages', 'chrome://settings/onStartup'],
  ['Memory Saver', 'performance memory sleep tabs discard', 'chrome://settings/performance'],
  ['Fonts', 'font size page zoom', 'chrome://settings/fonts'],
  ['Accessibility', 'captions caret browsing contrast', 'chrome://settings/accessibility'],
];

function sameDocument(url) {
  const target = new URL(url);
  return target.origin === location.origin && target.pathname === location.pathname;
}

function link(name, url, outside) {
  const a = document.createElement('a');
  a.href = url;
  a.textContent = name;
  if (outside) {
    a.className = 'outside';
    a.target = '_blank';
  }
  if (!outside && new URL(url).origin === location.origin) {
    a.setAttribute('aria-current', 'page');
  }
  return a;
}

function list(items, outside) {
  const ul = document.createElement('ul');
  ul.append(...items.map(({name, url}) => {
    const li = document.createElement('li');
    li.append(link(name, url, outside));
    return li;
  }));
  return ul;
}

// Scrolls to the place `hash` names on this page and marks it for a moment.
function showPlace(hash) {
  const place = hash && document.getElementById(hash.slice(1));
  if (!place) {
    return;
  }
  place.scrollIntoView({block: 'start'});
  place.classList.remove('found');
  void place.offsetWidth;  // restarts the animation
  place.classList.add('found');
}

function matches(query) {
  const words = query.toLowerCase().split(/\s+/).filter(Boolean);
  return SETTINGS.filter(([name, more]) => {
    const text = `${name} ${more}`.toLowerCase();
    return words.every((word) => text.includes(word));
  });
}

function build() {
  const nav = document.createElement('nav');
  nav.className = 'settings-nav';
  nav.setAttribute('aria-label', 'Settings');

  const title = document.createElement('div');
  title.className = 'title';
  title.textContent = 'Alerse Settings';

  const search = document.createElement('input');
  search.type = 'search';
  search.placeholder = 'Search settings';
  search.setAttribute('aria-label', 'Search settings');
  search.setAttribute('aria-controls', 'settings-results');

  const sections = document.createElement('div');
  sections.append(list(SECTIONS, false));
  const more = document.createElement('div');
  more.className = 'group';
  more.textContent = 'More';
  sections.append(more, list(MORE, true));

  const results = document.createElement('ul');
  results.id = 'settings-results';
  results.setAttribute('role', 'list');
  results.hidden = true;

  search.addEventListener('input', () => {
    const query = search.value.trim();
    sections.hidden = query !== '';
    results.hidden = query === '';
    if (!query) {
      return;
    }
    const hits = matches(query).map(([name, , url]) => {
      const li = document.createElement('li');
      li.className = 'hit';
      const a = link(name, url, !url.startsWith('chrome://alerse-'));
      a.removeAttribute('aria-current');
      const where = SECTIONS.find((s) => url.startsWith(s.url));
      const small = document.createElement('small');
      small.textContent = where ? where.name : 'Chromium settings';
      a.append(small);
      if (sameDocument(url)) {
        a.addEventListener('click', (e) => {
          e.preventDefault();
          history.replaceState(null, '', url);
          showPlace(new URL(url).hash);
        });
      }
      li.append(a);
      return li;
    });
    // What Alerse's list does not know, Chromium's settings may.
    const li = document.createElement('li');
    li.className = 'hit';
    li.append(link(`Search Chromium settings for "${query}"`,
        `chrome://settings/?search=${encodeURIComponent(query)}`, true));
    results.replaceChildren(...hits, li);
  });
  search.addEventListener('keydown', (e) => {
    if (e.key === 'Enter') {
      results.querySelector('a')?.click();
    } else if (e.key === 'Escape' && search.value) {
      search.value = '';
      search.dispatchEvent(new Event('input'));
    }
  });
  // Cmd+F / Ctrl+F finds a setting, as in Arc's settings window.
  document.addEventListener('keydown', (e) => {
    if ((isMac ? e.metaKey : e.ctrlKey) && e.key === 'f') {
      e.preventDefault();
      search.focus();
      search.select();
    }
  });

  nav.append(title, search, sections, results);
  document.body.prepend(nav);
  document.body.classList.add('with-nav');
  showPlace(location.hash);
}

// The Boosts panel over a page (?tab=) is not a settings page.
if (!new URLSearchParams(location.search).has('tab')) {
  build();
}
)JS";

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_COMMON_ALERSE_SETTINGS_NAV_INC_
