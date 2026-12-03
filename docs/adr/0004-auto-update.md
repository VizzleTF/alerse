# ADR-0004: Unattended updates

Status: accepted for Windows, 2026-12-03; macOS (Sparkle 2) designed, not built.
Windows installs updates only once a release manifest is signed with a key listed
in `src/chrome/browser/alerse_update/alerse_update_keys.h`. That list is empty
until the release key exists, so for now Alerse only tells about updates, as it
did before.

## Context

Up to 0.1.30 the update check
(`src/chrome/browser/alerse_update/alerse_update_checker.cc`) asked GitHub's API
for the platform's latest release a few minutes after startup and once a day. The
menus then offered a link to the release page, and the user installed the update
by hand. On 2026-12-03 the owner asked for updates that download and install
without the user.

The options were:

- Chromium's own updater (`chrome/updater`, the Omaha 4 protocol). It needs an
  Omaha-compatible server, which is not a static file, its own build and
  branding, and a service or scheduled task. That is too much to run for one
  maintainer.
- WinSparkle on Windows. It would show its own UI and still run the same
  installer, so it adds a DLL without adding anything we need.
- Our own updater in the browser on Windows and Sparkle 2 on macOS (chosen).

A source review of Chromium 158 established three facts:

- In-use updates work without Google Update. `setup.exe` registers the
  `rename-chrome-exe` AppCommand under `install_static::GetClientsKeyPath()`.
  Without `USE_GOOGLE_UPDATE_INTEGRATION` that path is the product's own key, and
  `upgrade_util::SwapNewChromeExeIfPresent` reads it from the same path.
  `DoUpgradeTasks` in `chrome_browser_main_win.cc` swaps `new_chrome.exe` in at
  the next start.
- Chromium's "Relaunch to update" UI cannot be used. It is behind
  `enable_update_notifications`, which is `is_chrome_branded`.
  `InstalledVersionPoller` and the outdated-build bubble are off in Chromium
  builds, so Alerse shows its own menu item.
- `mini_installer` passes its arguments on to `setup.exe` and returns its exit
  code (`installer::InstallStatus`).

## Decision

### Windows

When the daily check finds a newer release, an installed build (one with
`Application\VERSION\Installer\setup.exe`, which the portable zip lacks) does the
following:

1. Fetches `update-windows-<arch>.json` and `update-windows-<arch>.json.sig` from
   that release's assets (`releases/download/vX.Y.Z/`).
2. Checks the Ed25519 signature against `kUpdateKeys`. The manifest must name the
   release that was asked for, which prevents replaying an older signed manifest.
3. Takes the update only if this installation's random bucket (0 to 99, kept in
   Local State and never sent) is below the manifest's `rollout`.
4. Downloads the installer to a temporary file and checks its size and SHA-256.
   It then runs the installer with `--do-not-launch-chrome`. A download made this
   way has no Mark of the Web, so SmartScreen does not stop the unsigned
   installer.
5. When the installer succeeds (exit code 0, 1, 2 or 30), stores the version in
   `alerse.update.installed`. The menu item then reads "Relaunch to Update to
   Alerse X.Y.Z" and relaunches the browser.

Any failure leaves the item linking to the release page, and the next daily check
tries again. The `alerse.update.auto_install` pref (default true) turns
installing off, and checking stays on.

Because a release gets its manifest only after that architecture's package is
uploaded, an arm64 build never sees a release that does not yet have its
package.

### Signing

`tools/update_manifest.sh key` makes the key and prints its public half for
`alerse_update_keys.h`. `tools/update_manifest.sh sign` writes and signs a
manifest. The private key is a secret of the platform repository's
`release-signing` environment, which requires the owner's approval for every
run. A compromised workflow or branch therefore cannot ship a signed update by
itself. To rotate, a release first adds the next key to `kUpdateKeys`, and a
later release removes the old one.

### macOS (next)

Sparkle 2's framework goes into `Alerse.app/Contents/Frameworks` and is signed
with the same `Alerse Self-Signed` identity in `package.sh`. A small ObjC++
bridge in `alerse_update` drives `SPUUpdater`: it downloads automatically,
installs when the browser quits, and the menu's Check for Updates calls
`checkForUpdates`. The appcast is generated with Sparkle's `generate_appcast`
on the build Mac and uses `sparkle:phasedRolloutInterval` for staged rollouts.
Sparkle requires the update to carry the same code signature, so the self-signed
identity's backup (`signing-identity.sh export`) becomes essential.

## Consequences

- The first release with the updater is installed by hand. Updates install
  themselves from the release after that one.
- Updates happen only while Alerse runs. Nothing updates a browser that stays
  closed.
- There are no delta updates: each update downloads the full installer (about
  110 MB).
- The update check still asks the API to discover releases. Rate limits delay
  discovery but are retried, as before.
