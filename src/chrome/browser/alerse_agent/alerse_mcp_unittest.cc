// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_agent/alerse_mcp.h"

#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace alerse::agent {
namespace {

class EchoTools : public McpSession::Delegate {
 public:
  base::ListValue ListTools() override {
    return base::ListValue().Append(base::DictValue().Set("name", "echo"));
  }
  bool HasTool(std::string_view name) override { return name == "echo"; }
  void CallTool(const ClientInfo& client,
                const std::string& name,
                const base::DictValue& arguments,
                ToolDone done) override {
    last_client = client.name;
    if (arguments.FindBool("fail").value_or(false)) {
      std::move(done).Run(ToolResult::Error("failed on purpose"));
      return;
    }
    pending = std::move(done);
    pending_arguments = arguments.Clone();
  }

  std::string last_client;
  ToolDone pending;
  base::DictValue pending_arguments;
};

class McpSessionTest : public testing::Test {
 protected:
  McpSessionTest()
      : session_(&tools_,
                 base::BindRepeating(
                     [](std::vector<std::string>* sent, std::string line) {
                       sent->push_back(std::move(line));
                     },
                     &sent_)) {}

  base::DictValue Last() {
    EXPECT_FALSE(sent_.empty());
    return base::JSONReader::ReadDict(sent_.back(), base::JSON_PARSE_RFC)
        .value_or(base::DictValue());
  }

  EchoTools tools_;
  std::vector<std::string> sent_;
  McpSession session_;
};

TEST_F(McpSessionTest, Initialize) {
  session_.HandleMessage(
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{)"
      R"("protocolVersion":"2025-06-18","capabilities":{},)"
      R"("clientInfo":{"name":"claude-code","version":"2.1.0"}}})");
  base::DictValue reply = Last();
  EXPECT_EQ(*reply.FindInt("id"), 1);
  EXPECT_EQ(*reply.FindStringByDottedPath("result.protocolVersion"),
            "2025-06-18");
  EXPECT_EQ(*reply.FindStringByDottedPath("result.serverInfo.name"), "alerse");
  EXPECT_EQ(session_.client().name, "claude-code");
}

TEST_F(McpSessionTest, UnknownVersionGetsNewest) {
  session_.HandleMessage(
      R"({"jsonrpc":"2.0","id":"a","method":"initialize","params":{)"
      R"("protocolVersion":"1999-01-01"}})");
  EXPECT_EQ(*Last().FindStringByDottedPath("result.protocolVersion"),
            kProtocolVersions[0]);
  EXPECT_EQ(*Last().FindString("id"), "a");
}

TEST_F(McpSessionTest, NotificationsGetNoAnswer) {
  session_.HandleMessage(
      R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
  EXPECT_TRUE(sent_.empty());
}

TEST_F(McpSessionTest, Errors) {
  session_.HandleMessage("{not json");
  EXPECT_EQ(*Last().FindIntByDottedPath("error.code"), -32700);
  session_.HandleMessage(R"([{"jsonrpc":"2.0","id":1,"method":"ping"}])");
  EXPECT_EQ(*Last().FindIntByDottedPath("error.code"), -32600);
  session_.HandleMessage(R"({"jsonrpc":"2.0","id":2,"method":"nope"})");
  EXPECT_EQ(*Last().FindIntByDottedPath("error.code"), -32601);
  session_.HandleMessage(
      R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"x"}})");
  EXPECT_EQ(*Last().FindIntByDottedPath("error.code"), -32602);
}

TEST_F(McpSessionTest, ToolCallAnswersWhenDone) {
  session_.HandleMessage(
      R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{)"
      R"("name":"echo","arguments":{"text":"hi"}}})");
  EXPECT_TRUE(sent_.empty());
  ASSERT_TRUE(tools_.pending);
  std::move(tools_.pending)
      .Run(ToolResult::Ok(base::Value(base::DictValue().Set("text", "hi"))));
  base::DictValue reply = Last();
  EXPECT_EQ(*reply.FindInt("id"), 7);
  EXPECT_FALSE(*reply.FindBoolByDottedPath("result.isError"));
  EXPECT_EQ(*reply.FindStringByDottedPath("result.structuredContent.text"),
            "hi");
}

TEST_F(McpSessionTest, ToolErrorIsAResult) {
  session_.HandleMessage(
      R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{)"
      R"("name":"echo","arguments":{"fail":true}}})");
  base::DictValue reply = Last();
  EXPECT_TRUE(*reply.FindBoolByDottedPath("result.isError"));
  EXPECT_FALSE(reply.FindByDottedPath("result.structuredContent"));
}

TEST(LineFramerTest, SplitsLines) {
  LineFramer framer;
  std::vector<std::string> lines;
  EXPECT_TRUE(framer.Append("{\"a\":1}\r\n{\"b\"", &lines));
  EXPECT_EQ(lines, std::vector<std::string>({"{\"a\":1}"}));
  EXPECT_TRUE(framer.Append(":2}\n\n", &lines));
  EXPECT_EQ(lines, std::vector<std::string>({"{\"a\":1}", "{\"b\":2}"}));
}

TEST(LineFramerTest, RefusesHugeLine) {
  LineFramer framer;
  std::vector<std::string> lines;
  EXPECT_FALSE(framer.Append(std::string(kMaxMessageBytes + 1, 'x'), &lines));
}

}  // namespace
}  // namespace alerse::agent
