// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The files of chrome://alerse-settings, served by AlerseSettingsUI.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_SETTINGS_ALERSE_SETTINGS_PAGE_INC_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_SETTINGS_ALERSE_SETTINGS_PAGE_INC_

inline constexpr char kAlerseSettingsHtml[] = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Alerse Settings</title>
<link rel="stylesheet" href="base.css">
<link rel="stylesheet" href="settings_nav.css">
<link rel="stylesheet" href="alerse_settings.css">
<script type="module" src="settings_nav.js"></script>
<script type="module" src="alerse_settings.js"></script>
</head>
<body>
<main>
  <header>
    <h1>General</h1>
    <p class="lede">These apply to every Space. Each Space keeps its own
      logins, history and extensions.</p>
  </header>

  <section class="card" id="search">
    <h2>Search engine</h2>
    <p>What the address bar and the command bar search with.</p>
    <div id="engines" class="choices" role="radiogroup"
         aria-label="Search engine"></div>
  </section>

  <section class="card" id="appearance">
    <h2>Light or dark</h2>
    <div class="segmented" role="radiogroup" aria-label="Light or dark">
      <button type="button" role="radio" data-theme="system">Match the system</button>
      <button type="button" role="radio" data-theme="light">Light</button>
      <button type="button" role="radio" data-theme="dark">Dark</button>
    </div>
    <p class="note">A Space's color stays its own: change it with Edit Theme
      Color in the Space's menu.</p>
  </section>

  <section class="card" id="links">
    <h2>Looking at a link</h2>
    <label class="switch">
      <input id="peek" type="checkbox">
      <span><strong>Peek</strong>
        <span class="note">Shift+click a link, or click a link to another site
          in a pinned tab, and it opens over the page.</span></span>
    </label>
    <label class="switch">
      <input id="little-window" type="checkbox">
      <span><strong>Little window</strong>
        <span class="note">Links from other apps that no route takes open in
          a small window.</span></span>
    </label>
    <p><a href="chrome://alerse-links/">Route sites to Spaces…</a></p>
  </section>

  <section class="card" id="agents">
    <h2>Agents</h2>
    <label class="switch">
      <input id="agent" type="checkbox">
      <span><strong>Let AI agents use Alerse</strong>
        <span class="note">Claude and other agents on this computer can list
          and open tabs through alerse-mcp, and ask before they read a page.
          Takes effect when Alerse restarts. macOS and Linux only.</span></span>
    </label>
  </section>

  <section class="card" id="extensions">
    <h2>Extensions</h2>
    <label class="switch">
      <input id="web-store" type="checkbox">
      <span><strong>Use the Chrome Web Store</strong>
        <span class="note">Add extensions from it and keep them updated.
          Alerse then asks Google's server for extension updates; off, it
          does not contact Google.</span></span>
    </label>
    <p><a href="chrome://extensions/" target="_blank">Manage extensions</a></p>
  </section>

  <section class="card" id="default">
    <h2>Default browser</h2>
    <p id="default-state" class="note">Checking…</p>
    <button id="make-default" type="button" hidden>Make Alerse your browser</button>
  </section>

  <section class="card" id="updates">
    <h2>Updates</h2>
    <p id="version"></p>
    <p id="available" hidden></p>
    <label class="switch">
      <input id="update-enabled" type="checkbox">
      <span><strong>Check for updates once a day</strong>
        <span class="note">A plain request to GitHub for the latest release,
          without cookies.</span></span>
    </label>
    <label class="switch" id="beta-row">
      <input id="update-beta" type="checkbox">
      <span><strong>Beta updates</strong>
        <span class="note" id="beta-note">Tell me about pre-releases too.</span></span>
    </label>
  </section>

  <section class="card" id="privacy">
    <h2>Privacy</h2>
    <p class="note">Alerse sends nothing about you to anyone: no telemetry,
      analytics or crash reports.</p>
    <ul class="links">
      <li><a href="chrome://settings/clearBrowserData" target="_blank">Clear browsing data</a></li>
      <li><a href="chrome://settings/content" target="_blank">Site permissions</a></li>
      <li><a href="chrome://password-manager/" target="_blank">Passwords</a></li>
    </ul>
  </section>
</main>
</body>
</html>
)HTML";

inline constexpr char kAlerseSettingsCss[] = R"CSS(
.choices { display: grid; gap: 6px; }
.choice {
  display: grid;
  gap: 2px;
  text-align: left;
  justify-self: stretch;
  padding: 10px 12px;
}
.choice .note { font-weight: 400; }
.switch { display: grid; grid-template-columns: 1fr auto; gap: 16px;
  align-items: center; padding: 4px 0; cursor: pointer; margin: 0; }
.switch input { order: 2; }
.switch .note { display: block; font-weight: 400; }
.links { margin: 0; padding-left: 18px; display: grid; gap: 4px; }
)CSS";

inline constexpr char kAlerseSettingsJs[] = R"JS(
import {sendWithPromise} from 'chrome://resources/js/cr.js';

const $ = (id) => document.getElementById(id);

function check(group, button) {
  for (const b of group.querySelectorAll('[role=radio]')) {
    b.setAttribute('aria-checked', String(b === button));
  }
}

function renderEngines(engines) {
  $('engines').replaceChildren(...engines.map((engine) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'choice';
    b.setAttribute('role', 'radio');
    b.setAttribute('aria-checked', String(engine.current));
    const name = document.createElement('span');
    name.textContent = engine.name;
    const note = document.createElement('span');
    note.className = 'note';
    note.textContent = engine.note;
    b.append(name, note);
    b.addEventListener('click', async () => {
      await sendWithPromise('setSearchEngine', engine.id);
      check($('engines'), b);
    });
    return b;
  }));
}

async function loadGeneral() {
  const state = await sendWithPromise('getWelcomeState');
  renderEngines(state.engines);
  check($('appearance'), document.querySelector(`[data-theme=${state.theme}]`));
  $('peek').checked = state.options.peek;
  $('little-window').checked = state.options.littleWindow;
  $('agent').checked = state.options.agent;
  $('web-store').checked = state.webStore;
}

for (const b of document.querySelectorAll('[data-theme]')) {
  b.addEventListener('click', async () => {
    await sendWithPromise('setTheme', b.dataset.theme);
    check($('appearance'), b);
  });
}

for (const [id, name] of [['peek', 'peek'], ['little-window', 'littleWindow'],
                         ['agent', 'agent']]) {
  $(id).addEventListener('change', () => {
    sendWithPromise('setLinkOption', name, $(id).checked);
  });
}

$('web-store').addEventListener('change', async () => {
  $('web-store').checked = await sendWithPromise('setWebStore', $('web-store').checked);
});

function renderDefault(answer) {
  $('default-state').textContent = {
    yes: 'Alerse is your default browser.',
    no: 'Another browser opens your links.',
    unknown: 'Alerse cannot tell which browser opens your links.',
  }[answer];
  $('make-default').hidden = answer === 'yes';
}
$('make-default').addEventListener('click', async () => {
  renderDefault(await sendWithPromise('setDefaultBrowser', true));
});

function renderUpdates(state) {
  $('version').textContent = state.version ? `Alerse ${state.version}` : 'Alerse';
  $('available').hidden = !state.available;
  if (state.available) {
    const a = document.createElement('a');
    a.href = state.releaseUrl;
    a.target = '_blank';
    a.textContent = `Alerse ${state.available} is out: download it`;
    $('available').replaceChildren(a);
  }
  $('update-enabled').checked = state.enabled;
  $('update-beta').checked = state.beta;
  $('update-beta').disabled = state.betaAlways || !state.enabled;
  if (state.betaAlways) {
    $('beta-note').textContent = 'Every macOS release is a pre-release for now, so this stays on.';
  }
}
for (const [id, name] of [['update-enabled', 'enabled'], ['update-beta', 'beta']]) {
  $(id).addEventListener('change', async () => {
    renderUpdates(await sendWithPromise('setUpdateOption', name, $(id).checked));
  });
}

loadGeneral();
sendWithPromise('setDefaultBrowser', false).then(renderDefault);
sendWithPromise('getUpdateState').then(renderUpdates);
)JS";

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_SETTINGS_ALERSE_SETTINGS_PAGE_INC_
