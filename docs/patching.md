# Writing and refreshing patches

Alerse patches are diffs against the Chromium tree after the ungoogled-chromium and
platform patches. You edit them in a separate working tree, inside a platform checkout
(the examples use [alerse-win](https://github.com/VizzleTF/alerse-win)), and export
them into this repository, which is that checkout's `alerse` submodule.

To build a whole platform rather than change a patch, follow "Build from source" in that
platform's repository: [alerse-win](https://github.com/VizzleTF/alerse-win#build-from-source),
[alerse-mac](https://github.com/VizzleTF/alerse-mac#build-from-source),
[alerse-linux](https://github.com/VizzleTF/alerse-linux#build-from-source).

## Set up a working tree

Run from the root of an alerse-win checkout. `src/` is ignored by git.

```cmd
cd ungoogled-chromium-windows
python ungoogled-chromium\utils\downloads.py unpack -i ungoogled-chromium\downloads.ini -c build\download_cache ..\src
python ungoogled-chromium\utils\patches.py apply ..\src ungoogled-chromium\patches patches
cd ..\src
git init -q && git add -A && git commit -qm base
```

Then apply the patches listed in `alerse\patches\series`, in order, copy Alerse's own
files over the tree, and commit the result, so that `git diff` shows only what you
change next:

```cmd
for /f "eol=# delims=" %p in (..\alerse\patches\series) do git apply ..\alerse\patches\%p
xcopy /e /y /q ..\alerse\src .
git add -A && git commit -qm alerse
```

The `base` commit is ungoogled-chromium's tree, the `alerse` commit the series on top
of it.

## Alerse's own files

Files Alerse adds (the sidebar, Spaces, the command bar, sync) are not in patches.
They live in `src/` at their paths in the Chromium tree, and each platform's build
copies them over the source tree after the patches, as it does `branding/`. Patches
change only Chromium's own files, including the `BUILD.gn` lines that build Alerse's.

Edit these files in the working tree, then copy them back into `alerse\src\`. A new
file goes there too, never into a patch.

Text the user sees goes in `src/chrome/app/alerse_strings.grdp` as an `IDS_ALERSE_*`
message, read with `l10n_util::GetStringUTF16()`; a `$1` in a message goes inside
`<ph>`, or grit fails. A new message rebuilds every resource, so batch them. Colors are `kColorAlerse*` ids, set in
`src/chrome/browser/ui/color/alerse_color_mixer.cc` for dark, light and high-contrast
frames; a view reads them from its color provider instead of holding an `SkColor`.

## Add a patch

Each patch carries a `// Alerse: ...` comment that says why (a hunk that only adds an
`#include` or a build file's line may go without). Keep logic in Alerse's own files and only the hook in
the patch: a large hunk in a Chromium file is what conflicts on the next Chromium.

Never export a patch from the tree after ungoogled-chromium's domain substitution: its
rewritten names (`9oo91e`, `qjz9zk`, `m1cr050ft`, `ch40m1um`) must not appear in a patch.
Check every new patch for them.

1. Make the change in the working tree (`src\`, on top of the `alerse` commit).
2. Export the change to Chromium's files into the submodule, naming them, so that
   edits to Alerse's own files (which go back to `alerse\src\`, above) stay out of
   the patch:

   ```cmd
   git -C src diff --relative -- <chromium files> > alerse\patches\<area>\<name>.patch
   ```

3. Add `<area>/<name>.patch` to `alerse\patches\series`, then commit the change in the
   working tree, so the next patch's diff starts from it.
4. Run `python alerse\tools\check_patches.py <area>/<name>.patch`: it checks the series
   without a Chromium tree (every patch listed once, no substituted names, no new files,
   the `Alerse:` comment) and CI runs it on every push.
5. Check that the whole series still applies to a clean tree. In
   [alerse-linux](https://github.com/VizzleTF/alerse-linux), `./check-patches.sh`
   applies it to the Chromium release source in a few minutes, Alerse's patches with
   no fuzz; CI runs it on every push. alerse-win has the same `./check-patches.sh`
   for the Windows series, run on every push and pull request. In the working tree:

   ```cmd
   cd src
   set GIT_INDEX_FILE=%TEMP%\alerse-check.index
   git read-tree base
   for /f "eol=# delims=" %p in (..\alerse\patches\series) do git apply --cached ..\alerse\patches\%p
   ```

## Refresh after a Chromium update

Let git replay the series with three-way merges:

OLD and NEW below are commit ids: the `base` commit of the previous working tree and
the one of the new tree.

1. Set up the working tree on the new tag as above, up to the `base` commit, without
   Alerse's patches (NEW).
2. Fetch the old base into the same repository:
   `git -C src fetch <path-to-old-tree> base` (it lands as `FETCH_HEAD`; that is OLD).
3. Run:

   ```cmd
   python alerse\tools\rebase_patches.py import --repo src --base OLD
   git -C src config rerere.enabled true
   git -C src rebase --onto NEW OLD alerse-patches
   python alerse\tools\rebase_patches.py export --repo src --base NEW
   ```

   `import` turns each patch into a commit on the old base (message
   `alerse-patch: <path>`), the rebase moves them to the new one (resolve conflicts
   where it stops, then `git rebase --continue`), and `export` writes every commit back
   to its patch file. rerere remembers the resolutions for the next update.

The same branch works for everyday changes: amend the patch's commit on
`alerse-patches`, then `export --base NEW`. Check that the series still applies to the
base, as in Add a patch, before committing the patch files.

When Chromium already does what a hunk did, drop the hunk (157 turned the `kCtrlTabMru`
feature on by default, so `defaults/feature-defaults.patch` lost that hunk; it still
turns the pref of the same name on). When an
API changed, adapt the hunk to it, not Chromium back to the old API.

Alerse follows ungoogled-chromium, so a new Chromium is possible only once
ungoogled-chromium and the platform's port have released it. A port that is behind
builds from an older core: alerse-ios pins core 1c092e0 (0.1.1, 156) and
alerse-linux at a core from before Space profiles, since the 157 series does not apply
to 156. macOS builds from this core on Chromium 157 since 2026-11-21; earlier
pre-releases came from a 156 tree kept by hand on the build Mac.

The repository for the rebase does not need a full Chromium checkout: OLD and NEW
can hold only the files the series reads (its `--- a/` paths), OLD taken from the
previous working tree's `base` commit and NEW from the release tarball with the
ungoogled-chromium and platform patches applied, as `check-patches.sh` unpacks it.

### Chromium 158

The series moved to 158.0.8127.88 on branch `chromium-158` (2026-12-02), for
alerse-win's update to ungoogled-chromium-windows 158. 44 patches were rebased;
the API changes behind them:

- The vertical tab strip's top container lost the tab group unfocus button and
  `UpdateControlsVisibility()`: the layout now decides which of its buttons show.
  The Arc header patches drop `unfocus_button_`, and `spaces/collapsed-tab-strip.patch`
  shows the collapse button only while its action is visible, as before.
- `SyncServiceImpl::TryStartImpl()` gets one `Encryptor` instead of two;
  `sync/alerse-sync-core.patch` loads the Alerse account with it.
- `TabStripModel` close callbacks return `tabs::TabHandle`s;
  `spaces/empty-space.patch` keeps the handles it was given.
- The accelerator table is split into per-platform arrays: the split view keys
  replace the zoom entries in `kNonChromeOSAcceleratorMap`, and Alt+Shift+N leaves
  `kLinuxAndWinAcceleratorMap`.
- `kModernWebGuidanceURL` and `password_change_page_stability_waiter_unittest.cc`
  are gone from Chromium, and their hunks with them.

ungoogled-chromium-macos was still on 157.0.8103.78 then, so macOS stays on the
157 series: alerse-mac pins core 9a8953f, the head of branch `chromium-157`, until
the macOS port releases 158. Changes for the Mac before then go to `chromium-157`
too.

### Chromium 159

The series moved to 159.0.8154.112 on branch `chromium-159` (2026-12-24), for Windows
and macOS together: ungoogled-chromium-windows and -macos both released it. What
changed under the patches:

- `VerticalTabStripFocusSwipeController` ignores swipes unless a tab group is
  focused, which Alerse never has. `spaces/space-swipe.patch` skips that check while
  the sidebar has a Space switcher, or swipes would silently stop changing Spaces.
- `OmniboxPopupPresenterBase::GetPopupMinimumSize()` returned a reference to a
  constant size. `look/sidebar-address-bar.patch` makes it return the size by value,
  from `get_minimum_size()`, which keeps the popup's 560 px minimum; it now changes
  `omnibox_popup_content_delegate.h` too.
- The vertical tab strip's segmented control is gone, and the references to it in the
  Arc header patches with it.
- The sidebar's flyout constants are renamed (`kFlyoutShowMs` is `kShortExpandShowMs`).
- `kCurrentDataVersion` is 219 (`look/search-engine.patch`): Alerse already shipped 218, and
  the engine list changed again.
- Chromium turned the Topics API off itself, so its hunk is dropped.
- `IDS_TRANSLATE_BUBBLE_REVERT` is gone; Alerse has its own `IDS_ALERSE_TRANSLATE_REVERT`.
- In `src/`: `ToolbarActionsModel::GetPinnedActionIds()` returns a span,
  `TabStripModel::UpdateTabInSplit()` takes tab handles, and
  `ExecuteAddToNewSplitCommand()` is private, so the sidebar runs `CommandAddToSplit`.
- `VerticalTabStripTopContainer` overrides `VisibilityChanged()` itself, for an in-product
  help timer. `extensions/extensions-in-header-row.patch` adds its call there instead of
  a second override.
- `tab_strip_model.cc` no longer gets `webui_url_constants.h` through another header;
  `spaces/empty-space.patch` includes it.

## iOS patches

ungoogled-chromium has no iOS build, so iOS has its own series, `patches/series-ios`,
applied to a clean Chromium iOS checkout of the same version. It shares
`sync/alerse-sync-core.patch`, the platform-independent sync client, with the desktop
series; keep that patch applying to both trees.

## Branding and the product name

Binary files, such as the app icons, live in `branding/` at their paths in the Chromium
tree; each platform's build copies them over the source tree after patching. The icon
itself is drawn: `artwork/` holds it (`alerse_1024.png`, the same tile prepared at 16 to
512 px, `alerse.ico`), and `tools/make_icons.py` writes every branding file from it
(product logos, Windows tiles and `.ico`, macOS on Apple's grid, iOS without rounded
corners). Run it on a Mac to compile `app.icns` (iconutil) and `Assets.car` (actool) too;
`--mac-only` writes just those. `tools/rename_product.py` then renames Chromium to Alerse in the strings and moves the
translations to the new message IDs. Neither belongs in a patch.

## Building through a junction

Build from the tree's real path, kept short for MAX_PATH, not through a junction. A
junction gives esbuild two spellings of the same files, and DevTools' bundles then
imported some modules from paths outside the output (`devtools://devtools/src/chromium-.../`,
HTTP 404): DevTools opened blank in 0.1.3. `defaults/devtools-bundle-paths.patch` places
imports of `front_end` modules from their path inside `front_end`, whatever the path. After
a build, no resource in `resources.pak` should import a path containing the tree's
directory name (`chromium-<version>/third_party`).

## Incremental Windows builds

- Run ninja with `out\Default` on `PATH` (V8's build runs `gn` from there) and
  `DEPOT_TOOLS_WIN_TOOLCHAIN=0`, so it uses the installed Visual Studio.
- A change to `chrome/VERSION` (every release's stamp) rebuilds a large part of the
  tree and re-runs `chrome/updater`'s IDL step, which fails in `midl.py` with an
  `AssertionError` on the empty `.tlb` files the pruned tarball leaves under
  `third_party/win_build_output/midl/`. Delete those empty files; CI does not hit this
  (ungoogled-chromium-windows patches it out).
- A changed `cxxbridge.exe` command line makes ninja rebuild the whole tree.
