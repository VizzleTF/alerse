// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_TRANSLATE_CORE_BROWSER_ALERSE_TRANSLATE_ELEMENT_H_
#define COMPONENTS_TRANSLATE_CORE_BROWSER_ALERSE_TRANSLATE_ELEMENT_H_

#include "build/build_config.h"

namespace translate {

// Whether this build translates on the device: where Alerse ships its library
// (translate_kit/): Windows x64 and macOS arm64. Elsewhere translation stays
// off, as in ungoogled-chromium.
#if (BUILDFLAG(IS_WIN) && defined(ARCH_CPU_X86_64)) || \
    (BUILDFLAG(IS_MAC) && defined(ARCH_CPU_ARM64))
inline constexpr bool kAlerseOnDeviceTranslation = true;
#else
inline constexpr bool kAlerseOnDeviceTranslation = false;
#endif

// The languages Alerse translates between (its language packs, all paired with
// English), in Chromium's translate codes, for the context menu's Translate
// submenu.
inline constexpr const char* kAlerseTranslateLanguages[] = {
    "ar", "bg", "bn", "cs", "da", "de", "el", "en", "es", "fi",
    "fr", "hi", "hr", "hu", "id", "it", "iw", "ja", "kn", "ko",
    "lt", "mr", "nl", "no", "pl", "pt", "ro", "ru", "sk", "sl",
    "sv", "ta", "te", "th", "tr", "uk", "vi", "zh-CN", "zh-TW"};

// Alerse's page translation library, in place of the Google Translate
// Element that Chrome downloads. translate.js (cr.googleTranslate) drives it
// as it drives Google's: google.translate.TranslateService with isAvailable(),
// translatePage() and restore(). It translates on the device through the
// Translator API, which Alerse backs with Bergamot (translate_kit/), so no
// page text leaves the computer.
//
// A block whose children are all inline goes as HTML in one piece, so a
// sentence keeps its links and emphasis and is translated whole; text in a
// block that also holds other blocks goes node by node. Blocks on screen go
// first. A text starting with kAlerseHtmlMark is translated as HTML by
// translate_kit, which keeps the tags.
inline constexpr char kAlerseTranslateElementScript[] = R"JS(
(function() {
  const HTML_MARK = '<!--alerse-html-->';
  const SKIP = new Set(['SCRIPT', 'STYLE', 'NOSCRIPT', 'TEXTAREA', 'INPUT',
      'SELECT', 'OPTION', 'CODE', 'PRE', 'KBD', 'SAMP', 'SVG', 'MATH',
      'CANVAS', 'IFRAME', 'TEMPLATE', 'OBJECT']);
  const INLINE = new Set(['A', 'ABBR', 'B', 'BDI', 'BDO', 'BR', 'CITE', 'DATA',
      'DFN', 'EM', 'FONT', 'I', 'IMG', 'LABEL', 'MARK', 'Q', 'S', 'SMALL',
      'SPAN', 'STRONG', 'SUB', 'SUP', 'TIME', 'U', 'VAR', 'WBR', 'INS', 'DEL']);
  // Page language codes Chromium uses that the Translator API spells
  // differently.
  const CODES = {'iw': 'he', 'zh-CN': 'zh', 'zh-TW': 'zh-Hant', 'nb': 'no'};

  let saved = [];
  let run = 0;

  function skipped(el) {
    for (let e = el; e && e !== document.documentElement; e = e.parentElement) {
      if (SKIP.has(e.tagName) || e.isContentEditable ||
          e.getAttribute('translate') === 'no' ||
          e.classList.contains('notranslate')) {
        return true;
      }
    }
    return false;
  }

  function blockOf(node) {
    let e = node.parentElement;
    while (e && INLINE.has(e.tagName) && e.parentElement) {
      e = e.parentElement;
    }
    return e;
  }

  function onlyInline(el) {
    for (const child of el.querySelectorAll('*')) {
      if (!INLINE.has(child.tagName)) {
        return false;
      }
    }
    return true;
  }

  // Units to translate, in page order: {el} for a block sent as HTML, {node}
  // for a lone text node.
  function collect() {
    const units = [];
    const blocks = new Set();
    const walker = document.createTreeWalker(
        document.body, NodeFilter.SHOW_TEXT);
    for (let n = walker.nextNode(); n; n = walker.nextNode()) {
      if (!/\p{L}/u.test(n.nodeValue) || skipped(n.parentElement)) {
        continue;
      }
      const block = blockOf(n);
      if (block && block !== document.body && onlyInline(block)) {
        if (!blocks.has(block)) {
          blocks.add(block);
          units.push({el: block});
        }
      } else {
        units.push({node: n});
      }
    }
    return units;
  }

  function onScreen(unit) {
    const target = unit.el || unit.node.parentElement;
    const r = target.getBoundingClientRect();
    return r.bottom > 0 && r.top < innerHeight * 1.5;
  }

  async function translateUnit(translator, unit) {
    if (unit.el) {
      const before = unit.el.innerHTML;
      const after = await translator.translate(HTML_MARK + before);
      if (unit.el.innerHTML === before) {
        saved.push(() => { unit.el.innerHTML = before; });
        unit.el.innerHTML = after;
      }
      return;
    }
    const text = unit.node.nodeValue;
    const m = text.match(/^(\s*)([\s\S]*?)(\s*)$/);
    const after = await translator.translate(m[2]);
    if (unit.node.nodeValue === text) {
      saved.push(() => { unit.node.nodeValue = text; });
      unit.node.nodeValue = m[1] + after + m[3];
    }
  }

  async function translatePage(source, target, progress) {
    // another language for a translated page starts from the original
    restore();
    const mine = ++run;
    let translator;
    try {
      translator = await Translator.create({
        sourceLanguage: CODES[source] || source,
        targetLanguage: CODES[target] || target,
      });
    } catch (e) {
      console.error('Translate: ' + e);
      progress(0, true, 2);
      return;
    }
    const units = collect();
    const first = units.filter(onScreen);
    const rest = units.filter(u => !first.includes(u));
    let done = 0;
    for (const unit of first.concat(rest)) {
      if (mine !== run) {
        return;
      }
      try {
        await translateUnit(translator, unit);
      } catch (e) {
        console.error('Translate: ' + e);
      }
      done++;
      if (done === first.length) {
        progress(100, true, 0);
      }
    }
    if (first.length === 0 || done < first.length) {
      progress(100, true, 0);
    }
    translator.destroy();
  }

  function restore() {
    run++;
    for (const undo of saved.reverse()) {
      undo();
    }
    saved = [];
  }

  window.google = window.google || {};
  google.translate = google.translate || {};
  google.translate.TranslateService = function() {
    return {
      isAvailable: () => typeof Translator !== 'undefined',
      translatePage: translatePage,
      restore: restore,
    };
  };
  cr.googleTranslate.onTranslateElementLoad();
})();
)JS";

}  // namespace translate

#endif  // COMPONENTS_TRANSLATE_CORE_BROWSER_ALERSE_TRANSLATE_ELEMENT_H_
