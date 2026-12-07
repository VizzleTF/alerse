// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The look shared by Alerse's own pages (chrome://alerse-settings and the
// pages its sidebar lists), served to each as base.css.

#ifndef CHROME_BROWSER_UI_WEBUI_ALERSE_COMMON_ALERSE_PAGE_STYLE_INC_
#define CHROME_BROWSER_UI_WEBUI_ALERSE_COMMON_ALERSE_PAGE_STYLE_INC_

inline constexpr char kAlersePageBaseCss[] = R"CSS(
/* The look Alerse shares with the author's other apps (the Ellinika bot's
   design system, as Tremithia sizes it for a desktop window): iOS grouped
   cards on a grey ground, monochrome, pill buttons and switches. Color
   carries meaning only: ok, warn, bad. */
:root {
  color-scheme: light dark;
  --font: -apple-system, BlinkMacSystemFont, "SF Pro Text",
    "Segoe UI Variable Text", "Segoe UI", system-ui, sans-serif;
  --mono: ui-monospace, "SF Mono", "Cascadia Mono", Consolas, monospace;
  --t-large: 700 26px/1.2 var(--font);
  --t-title2: 600 18px/1.3 var(--font);
  --t-headline: 600 14px/1.35 var(--font);
  --t-body: 400 14px/1.45 var(--font);
  --t-footnote: 400 12px/1.35 var(--font);
  --t-caption: 600 11px/1.3 var(--font);
  --ease-spring: cubic-bezier(.34, 1.36, .64, 1);
  --r-card: 20px;
  --r-in: 14px;
  --r-sm: 10px;
  --r-btn: 999px;
  --bg: #f2f2f7;
  --surface: #ffffff;
  --surface-2: rgba(118, 118, 128, .12);
  --text: #000000;
  --text-2: #636366;
  --sep: rgba(60, 60, 67, .18);
  --accent: #000000;
  --on-accent: #ffffff;
  --accent-soft: rgba(0, 0, 0, .07);
  --ok: #1e7b34;
  --warn: #8f5200;
  --bad: #d70015;
  --bad-soft: rgba(215, 0, 21, .1);
  --track: #e3e3e8;
  --switch: #34c759;
  --hover: color-mix(in srgb, var(--text) 5%, transparent);
  --press: color-mix(in srgb, var(--text) 9%, transparent);
  /* The names the pages' own styles use. */
  --panel: var(--surface);
  --fg: var(--text);
  --muted: var(--text-2);
  --line: var(--sep);
  --accent-fg: var(--on-accent);
  --ring: var(--accent);
  --radius: var(--r-sm);
  --radius-lg: var(--r-card);
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #000000;
    --surface: #1c1c1e;
    --surface-2: rgba(118, 118, 128, .26);
    --text: #ffffff;
    --text-2: #a1a1a8;
    --sep: rgba(120, 120, 128, .36);
    --accent: #ffffff;
    --on-accent: #000000;
    --accent-soft: rgba(255, 255, 255, .1);
    --ok: #30d158;
    --warn: #ffd60a;
    --bad: #ff6961;
    --bad-soft: rgba(255, 105, 97, .18);
    --track: #39393d;
    --switch: #30d158;
  }
}
* { box-sizing: border-box; }
body {
  margin: 0;
  background: var(--bg);
  color: var(--text);
  font: var(--t-body);
  -webkit-font-smoothing: antialiased;
}
main {
  max-width: 40rem;
  margin: 0 auto;
  padding: 40px 24px;
  display: grid;
  gap: 24px;
}
h1 { margin: 0 0 4px; font: var(--t-large); letter-spacing: -.02em; }
h2 { margin: 0 0 2px; font: var(--t-headline); }
p { margin: 0; }
code, kbd { font-family: var(--mono); }
.lede, .card > p, #code > p { color: var(--muted); }
section, .card { display: grid; gap: 12px; }
/* Author display rules such as the one above beat the user agent's
   [hidden] rule, so a hidden section would still show. */
[hidden] { display: none !important; }
/* Cards sit flat on the grey ground, as grouped lists do. */
.card, #status, #code, .banner {
  background: var(--surface);
  border: 0;
  border-radius: var(--r-card);
  padding: 20px;
}
#setup { gap: 16px; }
label { font-weight: 500; margin-bottom: -6px; }
input, textarea, select {
  font: inherit;
  color: inherit;
  background: var(--surface-2);
  border: 0;
  border-radius: var(--r-sm);
  padding: 9px 12px;
}
input[type=search] { border-radius: var(--r-btn); padding-inline: 14px; }
textarea { resize: vertical; }
::placeholder { color: var(--muted); opacity: 1; }
/* A checkbox is an iOS switch. */
input[type=checkbox] {
  appearance: none;
  flex: none;
  position: relative;
  width: 40px;
  height: 24px;
  margin: 0;
  padding: 0;
  border-radius: var(--r-btn);
  background: var(--track);
  cursor: pointer;
}
input[type=checkbox]::after {
  content: "";
  position: absolute;
  top: 2px;
  left: 2px;
  width: 20px;
  height: 20px;
  border-radius: 50%;
  background: #fff;
  box-shadow: 0 2px 4px rgba(0, 0, 0, .2);
}
input[type=checkbox]:checked { background: var(--switch); }
input[type=checkbox]:checked::after { transform: translateX(16px); }
input[type=radio] { accent-color: var(--accent); }
/* One ring for everything the keyboard reaches. */
:focus-visible {
  outline: 3px solid var(--ring);
  outline-offset: 2px;
}
summary:focus-visible, a:focus-visible { border-radius: 6px; }
input:disabled, textarea:disabled, select:disabled { opacity: .4; }
a { color: var(--accent); }
button {
  font: var(--t-headline);
  color: var(--accent);
  background: var(--accent-soft);
  border: 0;
  border-radius: var(--r-btn);
  min-height: 36px;
  padding: 0 16px;
  cursor: pointer;
  justify-self: start;
}
button:hover:not(:disabled) { background: var(--press); }
button.primary {
  background: var(--accent);
  color: var(--on-accent);
}
button.primary:hover:not(:disabled) {
  background: color-mix(in srgb, var(--accent) 86%, var(--bg));
}
button.danger { color: var(--bad); background: var(--bad-soft); }
button.quiet { color: var(--muted); background: none; }
button.quiet:hover:not(:disabled) { background: var(--hover); }
button:disabled { opacity: .4; cursor: default; }
/* Motion: the sidebar's tokens (docs/design.md, "Motion"), fast and
   decelerating from the first frame. Hover and press answer in 90 ms,
   state changes take 160 ms, the page itself rises in over 240 ms. */
:root {
  --m-quick: 90ms;
  --m-standard: 160ms;
  --m-emphasized: 240ms;
  --ease-out: cubic-bezier(0, 0, .2, 1);
  --ease-emphasized: cubic-bezier(.32, .72, 0, 1);
}
button, input, select, textarea, a, .choice {
  transition: background-color var(--m-quick) var(--ease-out),
    color var(--m-quick) var(--ease-out),
    box-shadow var(--m-standard) var(--ease-out),
    opacity var(--m-quick) var(--ease-out),
    transform var(--m-quick) var(--ease-out);
}
input[type=checkbox] {
  transition: background-color var(--m-standard) var(--ease-out);
}
input[type=checkbox]::after {
  transition: transform var(--m-standard) var(--ease-spring),
    width var(--m-quick) var(--ease-out);
}
section, .sub, .confirm, .banner, .error, .result, .note {
  transition: opacity var(--m-standard) var(--ease-out),
    translate var(--m-standard) var(--ease-out);
  @starting-style { opacity: 0; translate: 0 4px; }
}
@media (prefers-reduced-motion: no-preference) {
  html { scroll-behavior: smooth; }
  /* The page rises in, one card after the other. */
  main > * { animation: rise var(--m-emphasized) var(--ease-emphasized) backwards; }
  main > :nth-child(2) { animation-delay: 20ms; }
  main > :nth-child(3) { animation-delay: 40ms; }
  main > :nth-child(4) { animation-delay: 60ms; }
  main > :nth-child(5) { animation-delay: 80ms; }
  main > :nth-child(n+6) { animation-delay: 100ms; }
  /* What is pressed sinks a little. */
  button:active:not(:disabled) { transform: scale(.97); }
  .choice:active:not(:disabled) { transform: scale(.99); }
  input[type=checkbox]:active::after { width: 24px; }
  input[type=checkbox]:checked:active::after { transform: translateX(12px); }
}
@keyframes rise { from { opacity: 0; transform: translateY(8px); } }
/* Reduced motion: nothing moves; fades stay, at the quick token. */
@media (prefers-reduced-motion: reduce) {
  * { animation: none !important; }
  *, *::after { transition-property: background-color, color, opacity !important;
    transition-duration: var(--m-quick) !important; }
  section, .sub, .confirm, .banner, .error, .result, .note {
    @starting-style { translate: none; }
  }
}
.choice {
  color: var(--text);
  font: var(--t-body);
  background: var(--surface-2);
  border-radius: var(--r-in);
}
.choice[aria-checked=true] {
  background: var(--accent-soft);
  box-shadow: inset 0 0 0 1.5px var(--accent);
}
/* iOS segmented control: the picked segment is a raised pill. */
.segmented {
  display: inline-grid;
  grid-auto-flow: column;
  grid-auto-columns: minmax(0, 1fr);
  justify-self: start;
  padding: 3px;
  border-radius: var(--r-btn);
  background: var(--surface-2);
}
.segmented button {
  color: var(--text);
  background: none;
  justify-self: stretch;
  min-height: 30px;
  padding: 0 16px;
  font-weight: 500;
}
.segmented [aria-checked=true] {
  background: var(--surface);
  box-shadow: 0 1px 3px rgba(0, 0, 0, .14);
}
@media (prefers-color-scheme: dark) {
  .segmented [aria-checked=true] { background: #636366; }
}
.actions { display: flex; gap: 8px; align-items: center; flex-wrap: wrap; }
.error { color: var(--bad); }
.note { color: var(--muted); }
)CSS";

#endif  // CHROME_BROWSER_UI_WEBUI_ALERSE_COMMON_ALERSE_PAGE_STYLE_INC_
