// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_AGENT_ALERSE_PINNED_EDITS_H_
#define CHROME_BROWSER_ALERSE_AGENT_ALERSE_PINNED_EDITS_H_

// The edits an agent asks for in one edit_pinned call, read and checked
// before the bookmark model sees them. A Space's pinned tabs are the
// bookmarks in its Space folder (alerse_space_folder.h).

#include <optional>
#include <string>
#include <vector>

#include "base/types/expected.h"
#include "base/values.h"

namespace alerse::agent {

inline constexpr size_t kMaxPinnedEdits = 500;

struct PinnedEdit {
  enum class Kind { kAddFolder, kAddLink, kMove, kRename, kRemove };

  PinnedEdit();
  PinnedEdit(const PinnedEdit&);
  PinnedEdit& operator=(const PinnedEdit&);
  ~PinnedEdit();

  Kind kind = Kind::kAddFolder;
  // The item to move, rename or remove: an id from search_pinned, or the key
  // of a folder added earlier in the call.
  std::string item;
  // The folder to add or move into, the same way; empty for the top level.
  std::string parent;
  // The position in `parent`; at its end when unset.
  std::optional<size_t> index;
  // A name for an added folder that later edits can use as its id.
  std::string key;
  std::string title;
  std::string url;
};

// Whether `ref` names an item by its id rather than by a key.
bool IsPinnedId(std::string_view ref);

// `edits` as edit_pinned gets them, or why they cannot be done.
base::expected<std::vector<PinnedEdit>, std::string> ParsePinnedEdits(
    const base::ListValue& edits);

}  // namespace alerse::agent

#endif  // CHROME_BROWSER_ALERSE_AGENT_ALERSE_PINNED_EDITS_H_
