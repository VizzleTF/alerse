// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_TOOLS_H_
#define CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_TOOLS_H_

// The agent's tools and the user's say over them
// (docs/adr/0004-agent-mcp.md). Every call passes the permission gate: the
// client must be approved, and an action above the client's level in a
// Space asks the user first. On the UI thread.

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/values.h"
#include "chrome/browser/alerse_agent/alerse_agent_access.h"
#include "chrome/browser/alerse_agent/alerse_mcp.h"
#include "chrome/browser/alerse_agent/alerse_pinned_edits.h"
#include "url/gurl.h"

class Profile;

namespace tabs {
class TabInterface;
}

namespace alerse::agent {

class AgentTools : public McpSession::Delegate {
 public:
  AgentTools();
  AgentTools(const AgentTools&) = delete;
  AgentTools& operator=(const AgentTools&) = delete;
  ~AgentTools() override;

  // McpSession::Delegate:
  base::ListValue ListTools() override;
  bool HasTool(std::string_view name) override;
  void CallTool(const ClientInfo& client,
                const std::string& name,
                const base::DictValue& arguments,
                ToolDone done) override;

 private:
  struct Call {
    Call();
    Call(Call&&) noexcept;
    Call& operator=(Call&&) noexcept;
    ~Call();

    std::string client;
    std::string name;
    base::DictValue arguments;
    ToolDone done;
  };

  // The gate: runs `call` once its client is approved, asking the user the
  // first time.
  void RunApproved(Call call);
  void OnApprovalAnswered(std::string client, bool approved);
  void Run(Call call);

  // Asks the user a yes/no question, one at a time; `answered` gets yes.
  // When `settled` returns true by the time the question's turn comes, an
  // earlier answer covered it: `answered` gets yes without a dialog.
  void Ask(std::u16string title,
           std::u16string message,
           base::OnceCallback<void(bool)> answered,
           base::RepeatingCallback<bool()> settled = {});
  void AskNext();
  void OnAsked(bool yes);

  // Runs `done` once `client` may do what `needed` allows in `space`:
  // at once when its level allows it, after a yes to `question` otherwise.
  // A yes raises the client's level in `space` to `needed`, kept in
  // kAgentClientsPref, so the same request is not asked again.
  void Require(const std::string& client,
               const base::FilePath& space,
               Access needed,
               std::u16string question,
               base::OnceCallback<void(bool)> done);

  Access AccessOf(std::string_view client, const base::FilePath& space) const;

  // Runs `done` with the agents' Space, made on first use.
  void WithAgentSpace(base::OnceCallback<void(Profile*)> done);

  void ListSpaces(Call call);
  void ListTabs(Call call);
  void GetActiveTab(Call call);
  void OpenTab(Call call);
  void OpenTabIn(Call call, GURL url, bool background, Profile* profile);
  void Navigate(Call call);
  void CloseTab(Call call);
  void FocusTab(Call call);
  void SwitchSpace(Call call);
  void GetPageText(Call call);
  void SearchHistory(Call call);
  void SearchPinned(Call call);
  void EditPinned(Call call);
  void ApplyPinnedEdits(Call call,
                        base::FilePath space,
                        std::vector<PinnedEdit> edits);

  base::DictValue DescribeTab(tabs::TabInterface* tab) const;
  // The tab `call` names, if the client may see it; else answers `call`.
  tabs::TabInterface* TabOf(Call& call);

  // Tabs an agent opened, by handle: it may navigate and close them.
  std::set<int> opened_tabs_;
  // Clients the user turned away in this run, so they are not asked again
  // until the next start.
  std::set<std::string> denied_;
  // Calls of clients waiting for the user's answer, by client.
  std::map<std::string, std::vector<Call>> waiting_;
  // Questions after the one shown.
  struct Question {
    std::u16string title;
    std::u16string message;
    base::OnceCallback<void(bool)> answered;
    base::RepeatingCallback<bool()> settled;
  };
  base::circular_deque<Question> questions_;
  bool asking_ = false;
  std::vector<base::OnceCallback<void(Profile*)>> agent_space_waiters_;
  base::CancelableTaskTracker history_tracker_;
  base::WeakPtrFactory<AgentTools> weak_factory_{this};
};

}  // namespace alerse::agent

#endif  // CHROME_BROWSER_ALERSE_AGENT_ALERSE_AGENT_TOOLS_H_
