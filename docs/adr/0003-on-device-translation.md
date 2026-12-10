# ADR-0003: On-device page translation with Bergamot

Status: accepted, 2026-11-29. Built on Windows x64 (0.1.27, the library next to
`chrome.dll`) and macOS arm64 (0.1.28, in the framework's `Libraries`); language
packs download on first use from
[alerse-translate-models](https://github.com/VizzleTF/alerse-translate-models)
releases. The Windows arm64 library is not built yet.

## Context

ungoogled-chromium keeps Chromium's translate UI but turns it off: without
`--translate-script-url` and a Google API key it never offers to translate,
because Chrome sends the page's text to Google's servers. On 2026-11-15 the owner
left translation out; on 2026-11-29 they asked for it and picked Bergamot, the
engine of Firefox Translations.

Chromium 157 has its own on-device translator: the Translator API and a sandboxed
service that loads a library, `libtranslatekit`, through a small C ABI (nine
functions, `components/on_device_translation/service/translate_kit_client.cc`).
Chrome downloads that library and its language packs from Google. The ABI has a
mock implementation in the tree, and `--translate-kit-binary-path` and
`--translate-kit-packages` point the service at another library and other packs.

Mozilla publishes Bergamot (`mozilla/translations`, `inference/`) and its models
under MPL-2.0. A model translates one direction to or from English; a direction
is 14 to 24 MB.

## Decision

We will translate on the device. Alerse ships its own `libtranslatekit`,
`alerse_translate_kit` (`translate_kit/`), built on Bergamot, so Chromium's
Translator API runs on Firefox's models and no text leaves the computer. A pair
without English goes through English, as in Firefox.

We will keep Chromium's translate UI and replace only what it runs in the page.
Without `--translate-script-url`, `TranslateScript` hands `translate.js` Alerse's
library (`alerse_translate_element.h`) in place of Google's Translate Element. That
library translates the page through the Translator API, blocks on screen first. A
block whose children are all inline goes as HTML, which Bergamot translates while
keeping the tags; other text goes node by node. The context menu has
"Translate to", and Blink lets the translate isolated world create a
translator without a user gesture. Alerse does not offer to translate by
itself: `translate.enabled` stays off, as in ungoogled-chromium, so the bubble
opens only from the menu (2026-12-10: the bubble popped up on pages in
languages the owner reads). Settings > Languages turns the offer back on.

## Consequences

Pages translate offline and privately, through the same bubble, settings and
"Show original" as Chrome. The Translator API works for sites too.

Alerse takes on the library, about 6.5 MB on Windows, and MPL-2.0 terms for the
Bergamot sources in it. It needs a native build per platform: Windows x64 is
built, macOS arm64 and Windows arm64 are not. Language packs must come from
somewhere: Alerse has to mirror Mozilla's models and install them on first use,
as Chrome's component updater does for its own.

Quality follows Mozilla's models, below Google's for many pairs, and a pair
without English loses some meaning through the pivot. Pages served over plain
HTTP do not translate, because the Translator API needs a secure context. A
translated block gets new HTML, so script state attached to its inline elements is
lost until "Show original". The gesture exception names the translate world by
its number (2), which must follow `chrome/common/chrome_isolated_world_ids.h`.

## Alternatives considered

- Chrome's own on-device translator was rejected: its library is Google's binary
  and its packs come from Google's servers.
- Google Translate through `--translate-script-url` was rejected: every page's
  text goes to Google, against Alerse's no-Google default.
- A server, as Brave does with Lingvanex or as LibreTranslate or DeepL would, was
  rejected: the page's text leaves the device, and someone runs the server.
- Bergamot in WebAssembly inside a bundled extension was rejected: it works without
  Chromium patches, but the UI is the extension's, not the browser's, and every
  page loads the engine again.
