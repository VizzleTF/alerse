// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_agent/alerse_pinned_edits.h"

#include "base/json/json_reader.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace alerse::agent {
namespace {

base::ListValue List(std::string_view json) {
  return std::move(
      base::JSONReader::Read(json, base::JSON_PARSE_RFC)->GetList());
}

TEST(PinnedEditsTest, KeysOfAddedFoldersAreRefs) {
  auto edits = ParsePinnedEdits(List(R"([
    {"op": "add_folder", "key": "ai", "title": "AI"},
    {"op": "move", "id": "231", "parent": "ai", "index": 0},
    {"op": "add", "parent": "ai", "title": "Claude", "url": "https://claude.ai/"},
    {"op": "rename", "id": "ai", "title": "AI tools"},
    {"op": "remove", "id": "12"}
  ])"));
  ASSERT_TRUE(edits.has_value()) << edits.error();
  ASSERT_EQ(edits->size(), 5u);
  EXPECT_EQ((*edits)[0].kind, PinnedEdit::Kind::kAddFolder);
  EXPECT_EQ((*edits)[1].parent, "ai");
  EXPECT_EQ((*edits)[1].index, 0u);
  EXPECT_FALSE((*edits)[2].index);
  EXPECT_EQ((*edits)[4].kind, PinnedEdit::Kind::kRemove);
}

TEST(PinnedEditsTest, Refused) {
  for (std::string_view json : {
           R"([])",
           R"([{"op": "copy", "id": "1"}])",
           R"([{"op": "move", "id": "ai"}])",
           R"([{"op": "move", "id": "5", "parent": "later"},
               {"op": "add_folder", "key": "later", "title": "Later"}])",
           R"([{"op": "add_folder", "key": "7", "title": "Seven"}])",
           R"([{"op": "add_folder", "key": "a", "title": "A"},
               {"op": "add_folder", "key": "a", "title": "B"}])",
           R"([{"op": "add_folder"}])",
           R"([{"op": "add", "title": "No address"}])",
           R"([{"op": "rename", "id": "3", "title": ""}])",
           R"([{"op": "move", "id": "3", "index": -1}])",
           R"([{"op": "remove", "id": "0"}])",
       }) {
    EXPECT_FALSE(ParsePinnedEdits(List(json)).has_value()) << json;
  }
}

}  // namespace
}  // namespace alerse::agent
