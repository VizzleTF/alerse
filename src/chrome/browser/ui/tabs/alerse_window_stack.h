// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_ALERSE_WINDOW_STACK_H_
#define CHROME_BROWSER_UI_TABS_ALERSE_WINDOW_STACK_H_

// The windows of one Alerse window (docs/adr/0001-space-profiles.md). Each
// Space is a profile, and Chromium ties a window to one profile, so an
// Alerse window is a stack of windows, one for each Space opened in it. They
// share one place on screen and exactly one is visible: switching Spaces
// shows the next and hides the previous.

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/scoped_observation.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/picture_in_picture/auto_picture_in_picture_tab_helper.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_collection_observer.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/tabs/alerse_space_registry.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "components/viz/common/frame_timing_details.h"
#include "ui/base/base_window.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/compositor/compositor.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace alerse {

// Runs as a stack is about to show `to` in the place of `from`, before `to`
// draws: the sidebar (the views layer) puts the arriving rows where their
// entrance starts (AlerseSidebarView::OnSpaceShown).
using SpaceShownFunction = void (*)(BrowserWindowInterface* from,
                                    BrowserWindowInterface* to);

inline SpaceShownFunction& SpaceShownHook() {
  static SpaceShownFunction hook = nullptr;
  return hook;
}

// Runs once `to` has presented that first frame and is alone on screen: the
// entrance plays from here, so none of it is spent before it can be seen.
using SpaceDrawnFunction = void (*)(BrowserWindowInterface* to);

inline SpaceDrawnFunction& SpaceDrawnHook() {
  static SpaceDrawnFunction hook = nullptr;
  return hook;
}

// The keys under which a window's session keeps its stack (SessionData()).
inline constexpr char kStackSessionKey[] = "alerse_stack";
inline constexpr char kStackShownSessionKey[] = "alerse_stack_shown";

// Which stack each window is a member of, and which member each stack shows.
// A window opened by Chromium (New Window, a restored session) starts a stack
// of its own on first use. Each member's session keeps its stack and the
// Space the stack shows, so a restart puts every window back on that Space
// (RestoreMember(), RestoredMemberOf(), session_restore.cc).
class WindowStacks : public BrowserCollectionObserver {
 public:
  static WindowStacks& Get() {
    static base::NoDestructor<WindowStacks> stacks;
    return *stacks;
  }

  // The stack of `browser`, a new one if it has none.
  int StackOf(BrowserWindowInterface* browser) {
    auto it = stacks_.find(browser);
    if (it != stacks_.end()) {
      return it->second;
    }
    const int stack = next_stack_++;
    visible_[stack] = browser;
    stacks_[browser] = stack;
    SaveStack(stack);
    return stack;
  }

  // What the session of `browser` keeps of its stack: the stack, as this run
  // names it, and the folder of the Space it shows.
  std::vector<std::pair<const char*, std::string>> SessionData(
      const BrowserWindowInterface* browser) const {
    auto it = stacks_.find(const_cast<BrowserWindowInterface*>(browser));
    if (it == stacks_.end()) {
      return {};
    }
    std::vector<std::pair<const char*, std::string>> data = {
        {kStackSessionKey, StackName(it->second)}};
    if (const BrowserWindowInterface* shown = Shown(it->second)) {
      data.emplace_back(
          kStackShownSessionKey,
          shown->GetProfile()->GetPath().BaseName().AsUTF8Unsafe());
    }
    return data;
  }

  // Puts `browser`, a window its profile's last session restored
  // (`extra_data` is what SessionData() saved), back in its stack. Returns
  // the Space that stack showed when it is another one: `browser` then stays
  // hidden until ShowRestoredSpace() shows that Space.
  base::FilePath RestoreMember(
      BrowserWindowInterface* browser,
      const std::map<std::string, std::string>& extra_data) {
    auto name = extra_data.find(kStackSessionKey);
    if (name == extra_data.end() || stacks_.contains(browser)) {
      return {};
    }
    auto restored = restored_.find(name->second);
    const int stack = restored != restored_.end() && HasMembers(restored->second)
                          ? restored->second
                          : (restored_[name->second] = next_stack_++);
    stacks_[browser] = stack;
    base::FilePath space;
    if (auto shown = extra_data.find(kStackShownSessionKey);
        shown != extra_data.end() && !Shown(stack)) {
      space = browser->GetProfile()->GetPath().DirName().Append(
          base::FilePath::FromUTF8Unsafe(shown->second));
      if (space == browser->GetProfile()->GetPath() ||
          std::ranges::none_of(ListSpaces(), [&space](const SpaceInfo& info) {
            return info.path == space;
          })) {
        space.clear();
      }
    }
    if (!Shown(stack) && space.empty()) {
      visible_[stack] = browser;
    }
    SaveStack(stack);
    return space;
  }

  // The window of `profile` in the stack the last session's window
  // (`extra_data`) was a member of, opened hidden if it has none; null if
  // that stack did not come back.
  BrowserWindowInterface* RestoredMemberOf(
      Profile* profile,
      const std::map<std::string, std::string>& extra_data) {
    auto name = extra_data.find(kStackSessionKey);
    auto restored =
        name == extra_data.end() ? restored_.end() : restored_.find(name->second);
    return restored != restored_.end() && HasMembers(restored->second)
               ? AddMember(restored->second, profile)
               : nullptr;
  }

  // Shows `member`, a member of a stack that shows none.
  void Reveal(BrowserWindowInterface* member) {
    auto it = stacks_.find(member);
    if (it == stacks_.end() || Shown(it->second)) {
      return;
    }
    visible_[it->second] = member;
    SetSpaceHidden(member, false);
    member->GetWindow()->Show();
    member->GetWindow()->Activate();
    SaveStack(it->second);
  }

  // The member of `stack` that shows the Space of `profile`, if any.
  BrowserWindowInterface* FindMember(int stack, Profile* profile) {
    for (const auto& [browser, id] : stacks_) {
      if (id == stack && browser->GetProfile() == profile) {
        return browser;
      }
    }
    return nullptr;
  }

  // The member `stack` shows, if it has one.
  BrowserWindowInterface* Shown(int stack) const {
    auto it = visible_.find(stack);
    return it == visible_.end() ? nullptr : it->second;
  }

  // Shows the Space of `profile` in the stack of `from`, in the place of the
  // member it shows now. The others hide once the next member has drawn, so
  // that no frame shows what is behind the window.
  void ShowSpace(BrowserWindowInterface* from, Profile* profile) {
    if (!profile) {
      return;
    }
    const int stack = StackOf(from);
    // Not always `from`: a hidden member asks too, when a link is routed
    // through it.
    BrowserWindowInterface* shown = Shown(stack) ? Shown(stack) : from;
    if (FindMember(stack, profile) == shown) {
      return;
    }
    BrowserWindowInterface* target = AddMember(stack, profile);
    if (!target) {
      return;
    }
    // The sidebar is the stack's: as wide, and as hidden, in every Space.
    auto* sidebar = tabs::VerticalTabStripStateController::From(shown);
    auto* next_sidebar = tabs::VerticalTabStripStateController::From(target);
    if (sidebar && next_sidebar) {
      if (next_sidebar->GetUncollapsedWidth() != sidebar->GetUncollapsedWidth()) {
        next_sidebar->SetUncollapsedWidth(sidebar->GetUncollapsedWidth());
      }
      if (next_sidebar->IsCollapsed() != sidebar->IsCollapsed()) {
        next_sidebar->RequestCollapse(sidebar->IsCollapsed());
      }
    }
    ui::BaseWindow* shown_window = shown->GetWindow();
    ui::BaseWindow* window = target->GetWindow();
    // The next member comes to the display the stack is on, unless the user
    // keeps each Space on its own (kSpaceOwnDisplayPref).
    const bool own_display = SpaceKeepsOwnDisplay();
    if (!own_display) {
      MoveToDisplayOf(target, shown_window);
    }
    // A member keeps its own full screen state, so the next one takes the
    // shown one's. Before it shows: macOS would put a window shown beside a
    // full screen one into full screen itself, having first sized it to the
    // screen, and that size is what it would return to.
    if (window->IsFullscreen() != shown_window->IsFullscreen()) {
      chrome::ToggleFullscreenMode(target, /*user_initiated=*/false);
    }
    if (shown_window->IsMaximized()) {
      window->Maximize();
    } else if (!shown_window->IsFullscreen()) {
      window->SetBounds(
          own_display ? OnDisplay(shown_window->GetBounds(),
                                  DisplayOf(window->GetBounds()))
                      : shown_window->GetBounds());
    }
    if (SpaceShownHook()) {
      SpaceShownHook()(shown, target);
    }
    views::Widget* shown_widget = views::Widget::GetWidgetForNativeWindow(
        shown_window->GetNativeWindow());
    views::Widget* widget =
        views::Widget::GetWidgetForNativeWindow(window->GetNativeWindow());
    std::vector<std::unique_ptr<views::Widget::PaintAsActiveLock>> locks;
#if BUILDFLAG(IS_MAC)
    // macOS shows a window that was hidden with the last frame it drew: the
    // rows as they were, in an inactive window's lighter colors. The next
    // member comes in transparent and shows with its first new frame
    // (HideOthersOnceDrawn), and until then the member it replaces keeps an
    // active window's colors though the keyboard has left it. Not in full
    // screen, where each member is a desktop of its own.
    if (widget && shown_widget && !shown_window->IsFullscreen()) {
      locks.push_back(shown_widget->LockPaintAsActive());
      locks.push_back(widget->LockPaintAsActive());
      widget->SetOpacity(0.0f);
    }
#endif
    window->Show();
    // A window shown for the first time shows as it was opened: maximized on
    // the display it opened on (views::Widget::Show()), whatever was done to
    // it while hidden.
    if (!own_display && !shown_window->IsFullscreen() &&
        DisplayOf(window->GetBounds()).id() !=
            DisplayOf(shown_window->GetBounds()).id()) {
      MoveToDisplayOf(target, shown_window);
      if (shown_window->IsMaximized()) {
        window->Maximize();
      }
    }
    window->Activate();
    // A dialog of the tab shows again with its window, without the keys:
    // the window has just taken them.
    if (widget) {
      for (views::Widget* child :
           views::Widget::GetAllChildWidgets(widget->GetNativeView())) {
        if (child != widget && child->IsModal() && child->IsVisible()) {
          child->Activate();
        }
      }
    }
    visible_[stack] = target;
    // A video playing in the Space left goes to picture-in-picture, as when
    // its tab is left; the arriving Space's own returns to its tab first.
    SetSpaceHidden(target, false);
    SetSpaceHidden(shown, true);
    HideOthersOnceDrawn(stack, target, std::move(locks));
    SaveStack(stack);
  }

  // The member of `stack` for the Space of `profile`, opened hidden if it
  // has none; null if the profile cannot have a window.
  BrowserWindowInterface* AddMember(int stack, Profile* profile) {
    if (BrowserWindowInterface* member = FindMember(stack, profile)) {
      return member;
    }
    if (GetBrowserWindowCreationStatusForProfile(*profile) !=
        BrowserWindowInterface::CreationStatus::kOk) {
      return nullptr;
    }
    // A Space without a light or dark of its own (one made later) takes the
    // shown Space's: the welcome page's pick, or a change made since.
    PrefService* own_prefs = profile->GetPrefs();
    if (BrowserWindowInterface* shown = Shown(stack);
        shown && !own_prefs->HasPrefPath(prefs::kBrowserColorScheme) &&
        shown->GetProfile()->GetPrefs()->HasPrefPath(
            prefs::kBrowserColorScheme)) {
      own_prefs->SetInteger(
          prefs::kBrowserColorScheme,
          shown->GetProfile()->GetPrefs()->GetInteger(
              prefs::kBrowserColorScheme));
    }
    // Not chrome::OpenEmptyWindow(), which opens the command bar: a Space
    // shows what it had, and an empty one shows nothing, as in Arc.
    BrowserWindowCreateParams params(BrowserWindowInterface::TYPE_NORMAL,
                                     profile, /*from_user_gesture=*/true);
    params.should_trigger_session_restore = true;
    BrowserWindowInterface* member = CreateBrowserWindow(std::move(params));
    if (member->GetTabStripModel()->empty()) {
      // The Space's session, if it has one, takes this tab's place
      // (session_restore.cc).
      chrome::AddTabAt(member, GURL("about:blank#arcomium-space"), -1,
                       /*foreground=*/true);
    }
    stacks_[member] = stack;
    SaveStack(stack);
    return member;
  }

  // Whether `browser` is a member its stack does not show. It closes with
  // the shown member, which asks about downloads for the whole stack
  // (spaces/stack-close-downloads.patch).
  bool IsHidden(const BrowserWindowInterface* browser) const {
    auto it = stacks_.find(const_cast<BrowserWindowInterface*>(browser));
    return it != stacks_.end() && Shown(it->second) != browser;
  }

  // Whether `a` and `b` are members of one stack.
  bool SameStack(const BrowserWindowInterface* a,
                 const BrowserWindowInterface* b) const {
    auto it_a = stacks_.find(const_cast<BrowserWindowInterface*>(a));
    auto it_b = stacks_.find(const_cast<BrowserWindowInterface*>(b));
    return it_a != stacks_.end() && it_b != stacks_.end() &&
           it_a->second == it_b->second;
  }

  // Marks `stack`'s other Spaces as preloaded; false if they already were.
  bool MarkPreloaded(int stack) { return preloaded_.insert(stack).second; }

  // BrowserCollectionObserver:
  void OnBrowserClosed(BrowserWindowInterface* browser) override {
    close_cancelled_.erase(browser);
    auto it = stacks_.find(browser);
    if (it == stacks_.end()) {
      return;
    }
    const int stack = it->second;
    stacks_.erase(it);
    if (visible_[stack] != browser) {
      return;
    }
    visible_.erase(stack);
    hide_generation_.erase(stack);
    paint_locks_.erase(stack);
    // The user closed the window they see: its hidden members go with it,
    // each saving its own session.
    std::set<BrowserWindowInterface*> members;
    for (const auto& [member, id] : stacks_) {
      if (id == stack) {
        members.insert(member);
      }
    }
    for (BrowserWindowInterface* member : members) {
      close_cancelled_[member] = member->RegisterBrowserCloseCancelled(
          base::BindRepeating(&WindowStacks::OnMemberCloseCancelled,
                              base::Unretained(this)));
      member->GetWindow()->Close();
    }
  }

 private:
  friend class base::NoDestructor<WindowStacks>;

  static display::Display DisplayOf(const gfx::Rect& bounds) {
    return display::Screen::Get()->GetDisplayMatching(bounds);
  }

  // `bounds` on `display`, where they sit on their own display's work area,
  // shrunk to fit.
  static gfx::Rect OnDisplay(gfx::Rect bounds, const display::Display& display) {
    const display::Display from = DisplayOf(bounds);
    if (from.id() == display.id()) {
      return bounds;
    }
    bounds.Offset(display.work_area().origin() - from.work_area().origin());
    bounds.AdjustToFit(display.work_area());
    return bounds;
  }

  // Puts the window of `member` on the display of `shown`, in the restored
  // place `shown` has there. Maximize() and full screen keep a window on its
  // display, so a window in either leaves it first. Not one in full screen on
  // macOS, where it is a desktop of its own.
  static void MoveToDisplayOf(BrowserWindowInterface* member,
                              ui::BaseWindow* shown) {
    ui::BaseWindow* window = member->GetWindow();
    const display::Display display = DisplayOf(shown->GetBounds());
    if (DisplayOf(window->GetBounds()).id() == display.id()) {
      return;
    }
    if (window->IsFullscreen()) {
#if BUILDFLAG(IS_MAC)
      return;
#else
      chrome::ToggleFullscreenMode(member, /*user_initiated=*/false);
#endif
    }
    if (window->IsMaximized()) {
      window->Restore();
    }
    window->SetBounds(OnDisplay(shown->GetRestoredBounds(), display));
  }

  // Every tab of `member` learns it, so that a tab made active while its
  // Space was hidden does not keep the state when it is left.
  static void SetSpaceHidden(BrowserWindowInterface* member, bool hidden) {
    TabStripModel* model = member->GetTabStripModel();
    for (int i = 0; i < model->count(); ++i) {
      if (auto* helper = AutoPictureInPictureTabHelper::FromWebContents(
              model->GetWebContentsAt(i))) {
        helper->OnSpaceHiddenChanged(hidden);
      }
    }
  }
  // A hidden member whose close waits on its page (Leave site?) shows, so
  // the question has a window and a page kept stays in sight.
  void OnMemberCloseCancelled(BrowserWindowInterface* member,
                              BrowserWindowInterface::ClosingStatus) {
    Reveal(member);
  }

  // This run's name for `stack`: names from an earlier run, kept in a
  // profile's session the run did not rewrite, match no stack of this one.
  static std::string StackName(int stack) {
    static const base::NoDestructor<std::string> run(
        base::NumberToString(base::RandUint64()));
    return *run + ":" + base::NumberToString(stack);
  }

  bool HasMembers(int stack) const {
    return std::ranges::any_of(
        stacks_, [stack](const auto& entry) { return entry.second == stack; });
  }

  // Tells the sessions of `stack`'s members what SessionData() now holds;
  // a rebuilt session asks SessionData() itself (session_service_base.cc).
  void SaveStack(int stack) {
    for (const auto& [member, id] : stacks_) {
      SessionService* service =
          id == stack ? SessionServiceFactory::GetForProfileIfExisting(
                            member->GetProfile())
                      : nullptr;
      if (!service) {
        continue;
      }
      for (const auto& [key, value] : SessionData(member)) {
        service->AddWindowExtraData(member->GetSessionID(), key, value);
      }
    }
  }

  WindowStacks() { observation_.Observe(GlobalBrowserCollection::GetInstance()); }
  ~WindowStacks() override = default;

  // A window shown again has nothing new to present until its first frame
  // (Windows and Linux drop a hidden window's buffers), so the members of
  // `stack` other than `target` stay until `target` has presented one.
  // `locks` are held until then.
  void HideOthersOnceDrawn(
      int stack,
      BrowserWindowInterface* target,
      std::vector<std::unique_ptr<views::Widget::PaintAsActiveLock>> locks) {
    const int generation = ++hide_generation_[stack];
    paint_locks_[stack] = std::move(locks);
    base::RepeatingClosure hide = base::BindRepeating(
        [](int stack, int generation) {
          WindowStacks& stacks = WindowStacks::Get();
          auto it = stacks.hide_generation_.find(stack);
          // A later switch owns the hiding now.
          if (it != stacks.hide_generation_.end() &&
              it->second == generation) {
            stacks.HideAllBut(stack);
          }
        },
        stack, generation);
    views::Widget* widget = views::Widget::GetWidgetForNativeWindow(
        target->GetWindow()->GetNativeWindow());
    if (ui::Compositor* compositor = widget ? widget->GetCompositor()
                                            : nullptr) {
      compositor->RequestSuccessfulPresentationTimeForNextFrame(base::BindOnce(
          [](base::RepeatingClosure hide, const viz::FrameTimingDetails&) {
            hide.Run();
          },
          hide));
      // A window with nothing new to draw presents no frame by itself.
      compositor->ScheduleFullRedraw();
    }
    // A window that presents nothing (occluded, minimized) must not keep two
    // members on screen. Hiding twice is harmless.
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, hide, base::Milliseconds(250));
  }

  void HideAllBut(int stack) {
    BrowserWindowInterface* shown = Shown(stack);
    if (!shown) {
      return;
    }
    auto opaque = [](BrowserWindowInterface* member) {
#if BUILDFLAG(IS_MAC)
      if (views::Widget* widget = views::Widget::GetWidgetForNativeWindow(
              member->GetWindow()->GetNativeWindow())) {
        widget->SetOpacity(1.0f);
      }
#endif
    };
    opaque(shown);
    if (SpaceDrawnHook()) {
      SpaceDrawnHook()(shown);
    }
    for (const auto& [member, id] : stacks_) {
      if (id == stack && member != shown) {
        member->GetWindow()->Hide();
        // One a later switch overtook while it was still transparent.
        opaque(member);
      }
    }
    paint_locks_.erase(stack);
  }

  std::map<BrowserWindowInterface*, int> stacks_;
  // The member each stack shows.
  std::map<int, BrowserWindowInterface*> visible_;
  // Counts each stack's switches: a pending hide of an earlier one does
  // nothing.
  std::map<int, int> hide_generation_;
  // The stacks whose other Spaces' windows were opened ahead (PreloadSpaces).
  std::set<int> preloaded_;
  // The stack this run gives each stack the last sessions name.
  std::map<std::string, int> restored_;
  // Each stack's windows kept in an active window's colors over a switch.
  std::map<int, std::vector<std::unique_ptr<views::Widget::PaintAsActiveLock>>>
      paint_locks_;
  // The members closed with their stack's shown one, until they close.
  std::map<BrowserWindowInterface*, base::CallbackListSubscription>
      close_cancelled_;
  int next_stack_ = 1;
  base::ScopedObservation<GlobalBrowserCollection, BrowserCollectionObserver>
      observation_{this};
};

// Runs with the window of the Space now shown; null if `from` closed while
// the profile loaded or the profile could not load.
using SpaceShownCallback = base::OnceCallback<void(BrowserWindowInterface*)>;

// Shows the Space whose profile lives in `path` in the place of `from`,
// loading the profile on its first use; `done` runs after the switch.
inline void ShowSpaceInStack(BrowserWindowInterface* from,
                             const base::FilePath& path,
                             SpaceShownCallback done = base::DoNothing()) {
  // Registers `from` before the profile loads: it may close meanwhile.
  const int stack = WindowStacks::Get().StackOf(from);
  g_browser_process->profile_manager()->CreateProfileAsync(
      path,
      base::BindOnce(
          [](int stack, base::FilePath from_path, SpaceShownCallback done,
             Profile* profile) {
            WindowStacks& stacks = WindowStacks::Get();
            Profile* from_profile =
                g_browser_process->profile_manager()->GetProfileByPath(
                    from_path);
            BrowserWindowInterface* from =
                from_profile ? stacks.FindMember(stack, from_profile) : nullptr;
            if (from && profile) {
              stacks.ShowSpace(from, profile);
            }
            std::move(done).Run(from && profile
                                    ? stacks.FindMember(stack, profile)
                                    : nullptr);
          },
          stack, from->GetProfile()->GetPath(), std::move(done)));
}

// Shows the Space in `path` in the stack of `member`, a restored window that
// RestoreMember() left hidden; `member` shows itself if that Space cannot
// load. `maximized`: as the stack was, which `member`, never shown, cannot
// pass on.
inline void ShowRestoredSpace(BrowserWindowInterface* member,
                              const base::FilePath& path,
                              bool maximized) {
  ShowSpaceInStack(
      member, path,
      base::BindOnce(
          [](int stack, base::FilePath own, bool maximized,
             BrowserWindowInterface* shown) {
            if (shown) {
              if (maximized) {
                shown->GetWindow()->Maximize();
              }
              return;
            }
            WindowStacks& stacks = WindowStacks::Get();
            Profile* profile =
                g_browser_process->profile_manager()->GetProfileByPath(own);
            if (BrowserWindowInterface* member =
                    profile ? stacks.FindMember(stack, profile) : nullptr) {
              stacks.Reveal(member);
            }
          },
          WindowStacks::Get().StackOf(member), member->GetProfile()->GetPath(),
          maximized));
}

// Opens the window of every other Space in the stack of `browser`, hidden,
// once per stack: a Space's first switch then shows a window that has
// already restored its session and drawn its sidebar, not one that builds
// itself on screen. Only for the member a stack shows.
inline void PreloadSpaces(BrowserWindowInterface* browser) {
  Profile* own = browser->GetProfile();
  if (own->IsOffTheRecord() ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return;
  }
  WindowStacks& stacks = WindowStacks::Get();
  const int stack = stacks.StackOf(browser);
  if (stacks.Shown(stack) != browser || !stacks.MarkPreloaded(stack)) {
    return;
  }
  for (const SpaceInfo& space : ListSpaces()) {
    if (space.path == own->GetPath()) {
      continue;
    }
    g_browser_process->profile_manager()->CreateProfileAsync(
        space.path, base::BindOnce(
                        [](int stack, Profile* profile) {
                          WindowStacks& stacks = WindowStacks::Get();
                          // The stack may have closed while it loaded.
                          if (profile && stacks.Shown(stack)) {
                            stacks.AddMember(stack, profile);
                          }
                        },
                        stack));
  }
}

// Opens `url` in a new tab of the Space in `path` and shows that Space in
// the place of `from`.
inline void OpenUrlInSpace(BrowserWindowInterface* from,
                           const base::FilePath& path,
                           const GURL& url) {
  ShowSpaceInStack(from, path,
                   base::BindOnce(
                       [](GURL url, BrowserWindowInterface* member) {
                         if (!member) {
                           return;
                         }
                         // Not a link from another app: no route applies.
                         NavigateParams params(
                             member, url, ui::PAGE_TRANSITION_AUTO_BOOKMARK);
                         params.disposition =
                             WindowOpenDisposition::NEW_FOREGROUND_TAB;
                         Navigate(&params);
                       },
                       url));
}

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_TABS_ALERSE_WINDOW_STACK_H_
