// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The files of chrome://alerse-links, served by AlerseLinksUI.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_LINKS_PAGE_INC_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_LINKS_PAGE_INC_

inline constexpr char kAlerseLinksHtml[] = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Link routing</title>
<link rel="stylesheet" href="base.css">
<link rel="stylesheet" href="settings_nav.css">
<link rel="stylesheet" href="alerse_links.css">
<script type="module" src="alerse_links.js"></script>
<script type="module" src="settings_nav.js"></script>
</head>
<body>
<main>
  <header>
    <h1>Link routing</h1>
    <p class="lede">Choose the Space where links from other apps open, by
      site: links to github.com from a chat or mail app can open in your Work
      Space, signed in to work accounts. Links you open inside Alerse stay in
      the Space you are in.</p>
  </header>

  <section class="card">
    <h2>Looking at a link</h2>
    <label class="switch">
      <input id="peek" type="checkbox">
      <span><strong>Peek</strong>
        <span class="note">Shift+click a link, or click a link to another site
          in a pinned tab, and it opens over the page. Open as Tab keeps it;
          Esc closes it.</span></span>
    </label>
    <label class="switch">
      <input id="little-window" type="checkbox">
      <span><strong>Little window</strong>
        <span class="note" id="little-note">New Little Window (Ctrl+Alt+N)
          opens a small window for a quick look, and links from other apps
          that no route below takes open in one. Open in your Space (Ctrl+O)
          moves its page to a tab; the arrow next to it picks
          another Space.</span></span>
    </label>
  </section>

  <section id="google-account" class="card">
    <h2>Google account</h2>
    <p class="note">Google opens Gmail, Calendar, Docs and its other services
      in the account you signed in to first. Set a Space's account, and links
      to them from the address bar, pinned items, other apps and other sites
      open in it, however many accounts you add. Leave it empty to let Google
      choose.</p>
    <ul id="accounts" class="accounts"></ul>
    <p id="account-error" class="error" role="alert" hidden></p>
  </section>

  <form id="add" class="card" novalidate>
    <h2>Add a route</h2>
    <div class="fields">
      <div class="field">
        <label for="pattern">Site</label>
        <input id="pattern" placeholder="github.com or github.com/your-team"
            autocomplete="off" spellcheck="false">
      </div>
      <div class="field">
        <label for="space">Opens in</label>
        <select id="space"></select>
      </div>
    </div>
    <p id="add-error" class="error" role="alert" hidden></p>
    <button class="primary" type="submit">Add route</button>
  </form>

  <section class="card">
    <h2>Routes</h2>
    <p id="empty" class="note">No routes yet: links from other apps open in
      the Space you were in last.</p>
    <ul id="routes" class="routes"></ul>
  </section>
</main>
</body>
</html>
)HTML";

inline constexpr char kAlerseLinksCss[] = R"CSS(
.switch { display: grid; grid-template-columns: auto 1fr; gap: 10px;
  align-items: start; padding: 6px 0; cursor: pointer; }
.switch input { margin-top: 3px; }
.switch .note { display: block; }
.fields { display: grid; grid-template-columns: 2fr 1fr; gap: 12px; }
@media (max-width: 30rem) { .fields { grid-template-columns: 1fr; } }
.field { display: grid; gap: 6px; min-width: 0; }
.field label { margin: 0; }
select { padding: 7px 8px; }
.routes { list-style: none; margin: 0; padding: 0; display: grid; }
.routes li {
  display: grid;
  grid-template-columns: minmax(0, 1fr) auto auto;
  align-items: center;
  gap: 12px;
  padding: 8px 0;
  border-top: 1px solid var(--line);
}
.routes li:first-child { border-top: 0; }
.site { overflow-wrap: anywhere; font-weight: 500; }
.accounts { list-style: none; margin: 12px 0 0; padding: 0; display: grid; gap: 8px; }
.accounts li {
  display: grid;
  grid-template-columns: minmax(6rem, 1fr) 2fr;
  align-items: center;
  gap: 12px;
}
.accounts label { margin: 0; overflow-wrap: anywhere; }
.target { color: var(--muted); white-space: nowrap; }
.target::before { content: "\2192\00a0"; }
)CSS";

inline constexpr char kAlerseLinksJs[] = R"JS(
import {sendWithPromise} from 'chrome://resources/js/cr.js';

const $ = (id) => document.getElementById(id);

// The shortcuts in the platform's own keys.
if (navigator.userAgent.includes('Mac OS')) {
  $('little-note').textContent = $('little-note').textContent
      .replace('Ctrl+Alt+N', '⌥⌘N').replaceAll('Ctrl+', '⌘');
}

function render(state) {
  $('peek').checked = state.options.peek;
  $('little-window').checked = state.options.littleWindow;
  const select = $('space');
  const chosen = select.value;
  select.replaceChildren(...state.spaces.map((space) => new Option(space.name, space.id)));
  if (state.spaces.some((space) => space.id === chosen)) {
    select.value = chosen;
  } else if (state.spaces.length > 1) {
    select.value = state.spaces[1].id;  // the first Space after Home
  }

  renderAccounts(state.googleAccounts);

  $('empty').hidden = state.routes.length > 0;
  $('routes').replaceChildren(...state.routes.map((route) => {
    const li = document.createElement('li');
    const site = document.createElement('span');
    site.className = 'site';
    site.textContent = route.pattern;
    const target = document.createElement('span');
    target.className = 'target';
    target.textContent = route.name;
    const remove = document.createElement('button');
    remove.className = 'quiet';
    remove.textContent = 'Remove';
    remove.setAttribute('aria-label', `Remove the route for ${route.pattern}`);
    remove.addEventListener('click', async () => {
      render(await sendWithPromise('removeRoute', route.pattern));
    });
    li.append(site, target, remove);
    return li;
  }));
}

// Rebuilt only when the Spaces change, so a field keeps focus and what is
// typed in it.
let accountSpaces = '';
function renderAccounts(accounts) {
  const key = JSON.stringify(accounts.map((space) => [space.id, space.name]));
  if (key === accountSpaces) {
    for (const space of accounts) {
      const input = document.getElementById(`account-${space.id}`);
      if (input && document.activeElement !== input) {
        input.value = space.email;
      }
    }
    return;
  }
  accountSpaces = key;
  $('accounts').replaceChildren(...accounts.map((space) => {
    const li = document.createElement('li');
    const label = document.createElement('label');
    label.textContent = space.name;
    label.htmlFor = `account-${space.id}`;
    const input = document.createElement('input');
    input.id = `account-${space.id}`;
    input.type = 'email';
    input.placeholder = 'you@work.com';
    input.autocomplete = 'off';
    input.spellcheck = false;
    input.value = space.email;
    input.addEventListener('change', async () => {
      $('account-error').hidden = true;
      try {
        render(await sendWithPromise('setGoogleAccount', space.id, input.value));
        input.value = input.value.trim().toLowerCase();
      } catch (message) {
        $('account-error').textContent = String(message);
        $('account-error').hidden = false;
      }
    });
    li.append(label, input);
    return li;
  }));
}

$('add').addEventListener('submit', async (e) => {
  e.preventDefault();
  $('add-error').hidden = true;
  try {
    render(await sendWithPromise('addRoute', $('pattern').value, $('space').value));
    $('pattern').value = '';
  } catch (message) {
    $('add-error').textContent = String(message);
    $('add-error').hidden = false;
  }
});

for (const [id, name] of [['peek', 'peek'], ['little-window', 'littleWindow']]) {
  $(id).addEventListener('change', async () => {
    render(await sendWithPromise('setLinkOption', name, $(id).checked));
  });
}

// The Space menu's Google Account... opens this page with ?space=<id>.
sendWithPromise('getState').then((state) => {
  render(state);
  const space = new URLSearchParams(location.search).get('space');
  const input = space === null ? null :
      document.getElementById(`account-${space}`);
  if (input) {
    input.scrollIntoView({block: 'center'});
    input.focus();
  }
});
)JS";

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_LINKS_ALERSE_LINKS_PAGE_INC_
