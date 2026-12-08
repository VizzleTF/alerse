// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_agent/alerse_pinned_edits.h"

#include <set>
#include <utility>

#include "base/strings/string_number_conversions.h"

namespace alerse::agent {

namespace {

using Kind = PinnedEdit::Kind;

constexpr std::pair<std::string_view, Kind> kKinds[] = {
    {"add_folder", Kind::kAddFolder},
    {"add", Kind::kAddLink},
    {"move", Kind::kMove},
    {"rename", Kind::kRename},
    {"remove", Kind::kRemove},
};

std::string StringOf(const base::DictValue& dict, std::string_view key) {
  const std::string* value = dict.FindString(key);
  return value ? *value : std::string();
}

}  // namespace

PinnedEdit::PinnedEdit() = default;
PinnedEdit::PinnedEdit(const PinnedEdit&) = default;
PinnedEdit& PinnedEdit::operator=(const PinnedEdit&) = default;
PinnedEdit::~PinnedEdit() = default;

bool IsPinnedId(std::string_view ref) {
  int64_t id;
  return base::StringToInt64(ref, &id) && id > 0;
}

base::expected<std::vector<PinnedEdit>, std::string> ParsePinnedEdits(
    const base::ListValue& edits) {
  if (edits.empty()) {
    return base::unexpected("`edits` is empty.");
  }
  if (edits.size() > kMaxPinnedEdits) {
    return base::unexpected("At most 500 edits in one call.");
  }
  std::vector<PinnedEdit> result;
  std::set<std::string> keys;
  // A ref is an id or a key defined by an earlier edit.
  auto known = [&keys](const std::string& ref) {
    return IsPinnedId(ref) || keys.contains(ref);
  };
  for (size_t i = 0; i < edits.size(); ++i) {
    const std::string at = "Edit " + base::NumberToString(i + 1) + ": ";
    const base::DictValue* dict = edits[i].GetIfDict();
    if (!dict) {
      return base::unexpected(at + "not an object.");
    }
    PinnedEdit edit;
    const std::string op = StringOf(*dict, "op");
    std::optional<Kind> kind;
    for (const auto& [name, known_kind] : kKinds) {
      if (op == name) {
        kind = known_kind;
      }
    }
    if (!kind) {
      return base::unexpected(at + "unknown op \"" + op + "\".");
    }
    edit.kind = *kind;
    edit.item = StringOf(*dict, "id");
    edit.parent = StringOf(*dict, "parent");
    edit.key = StringOf(*dict, "key");
    edit.title = StringOf(*dict, "title");
    edit.url = StringOf(*dict, "url");
    if (std::optional<int> index = dict->FindInt("index")) {
      if (*index < 0) {
        return base::unexpected(at + "`index` is negative.");
      }
      edit.index = static_cast<size_t>(*index);
    }

    const bool adds =
        edit.kind == Kind::kAddFolder || edit.kind == Kind::kAddLink;
    if (!adds && !known(edit.item)) {
      return base::unexpected(at +
                              "`id` must be an id from search_pinned or "
                              "the key of a folder added before.");
    }
    if (!edit.parent.empty() && !known(edit.parent)) {
      return base::unexpected(at + "`parent` \"" + edit.parent +
                              "\" is no id or key added before.");
    }
    switch (edit.kind) {
      case Kind::kAddFolder:
        if (edit.title.empty()) {
          return base::unexpected(at + "a folder needs a `title`.");
        }
        if (!edit.key.empty()) {
          if (IsPinnedId(edit.key) || !keys.insert(edit.key).second) {
            return base::unexpected(at + "`key` \"" + edit.key +
                                    "\" is a number or used twice.");
          }
        }
        break;
      case Kind::kAddLink:
        if (edit.url.empty()) {
          return base::unexpected(at + "a link needs a `url`.");
        }
        break;
      case Kind::kRename:
        if (edit.title.empty()) {
          return base::unexpected(at + "`title` is empty.");
        }
        break;
      case Kind::kMove:
      case Kind::kRemove:
        break;
    }
    result.push_back(std::move(edit));
  }
  return result;
}

}  // namespace alerse::agent
