/*
 * tests_agent_server.cpp
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 */


/*
 * The AI agent (MCP) server: the JSON-RPC protocol, each tool on a real document, undo of the
 * edits of the agent, and round trips through the socket.
 */

#include "ct_dialogs.h"
#include "tests_gui_common.h"
#include "ct_agent_server.h"
#include "ct_drawing.h"
#include "ct_json.h"
#include "ct_node_commands.h"
#include "ct_pixbuf.h"
#include "ct_storage_control.h"
#include <QDialog>
#include <QLocalSocket>
#include <QMenu>
#include <QTimer>
#include <QTemporaryDir>

using json = CtJson;

// For the messages of the tests
static std::ostream& operator<<(std::ostream& stream, const CtJson& value)
{
    return stream << (value.is_array() or value.is_object() ? value.dump() : value.is_string() ? value.get<std::string>() : value.dump());
}

class AgentServerGUI : public GuiTest
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE(_backupTemp.isValid());
        // the backup before the first change goes to a temporary folder, not next to the test document
        _config().customBackupDirOn = true;
        _config().customBackupDir = _backupDir;
        answer_questions();
        CtAgentServer::set_clock_hook([this]() { return _now; });
        CtAgentServer::reset_session();
        _pWin = open_shown(UT::testCtbDocPath);
    }
    void TearDown() override
    {
        CtAgentServer::set_confirm_hook(nullptr);
        CtAgentServer::set_clock_hook(nullptr);
        CtAgentServer::reset_session();
        _config().customBackupDirOn = false;
        _config().customBackupDir.clear();
    }

    CtConfig& _config() { return *CtConfig::GetCtConfig(); }
    CtTreeStore& store() { return _pWin->get_tree_store(); }
    CtCommandBridge& bridge() { return *_pWin->get_command_bridge(); }
    int position_of(const int64_t nodeId) { return store().get_node_from_node_id(nodeId).get_position(); }

    // The dialog that asks the user is answered here
    void answer_questions()
    {
        CtAgentServer::set_confirm_hook([this](const std::string& summary, const std::vector<std::string>& details) {
            _asked.push_back(summary + (details.empty() ? "" : " | " + details.front()));
            return _answer;
        });
    }

    // Runs a tool that must succeed and returns its result
    json call_ok(const std::string& tool, const json& args)
    {
        bool isError{true};
        const std::string result = CtAgentServer::call_tool(_pWin, tool, args.dump(), isError);
        QApplication::processEvents();
        EXPECT_FALSE(isError) << tool << ": " << result;
        return json::parse(result);
    }
    // Runs a tool that must refuse and returns its error message
    std::string call_err(const std::string& tool, const json& args)
    {
        bool isError{false};
        const std::string result = CtAgentServer::call_tool(_pWin, tool, args.dump(), isError);
        QApplication::processEvents();
        EXPECT_TRUE(isError) << tool << ": " << result;
        return json::parse(result).value("error", "");
    }
    // Text inside the <note_content> marker that tools put around document text
    static std::string unwrap_note(const std::string& text)
    {
        const size_t open = text.find('>');
        const size_t close = text.rfind("</");
        if (0 != text.rfind("<note_content", 0) or std::string::npos == open or std::string::npos == close or close < open) {
            ADD_FAILURE() << "not inside a note_content marker: " << text;
            return text;
        }
        return text.substr(open + 1, close - open - 1);
    }
    std::string node_text(const int64_t nodeId) { return unwrap_note(call_ok("read_node", {{"id", nodeId}}).value("text", "")); }
    std::vector<CtWidgetDesc> tables_of(const int64_t nodeId)
    {
        std::vector<CtWidgetDesc> tables;
        for (const PlacedObject& object : objects_of(store().get_node_from_node_id(nodeId))) {
            if (CtAnchWidgType::TableRich == object.desc.type) tables.push_back(object.desc);
        }
        return tables;
    }

    const QTemporaryDir      _backupTemp;
    const std::string        _backupDir{_backupTemp.path().toStdString()};
    CtMainWin*               _pWin{nullptr};
    // the tests can run at the same time in several programs
    const std::string        _session{ct_format("_test_{}", QCoreApplication::applicationPid())};
    CtAgentServer            _server{[this]() { return _pWin; }, _session};
    int                      _answer{1}; // 0 deny, 1 allow, 2 allow deletions for 10 minutes
    std::vector<std::string> _asked;
    int64_t                  _now{ct_monotonic_usec()};
};

TEST_F(AgentServerGUI, Protocol)
{
    // --- MCP protocol
    {
        const json init = json::parse(_server.handle_message(
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"test","version":"1"}}})"));
        EXPECT_EQ(1, init["id"]);
        EXPECT_EQ("2025-06-18", init["result"]["protocolVersion"]);
        EXPECT_EQ("morello", init["result"]["serverInfo"]["name"]);
        EXPECT_TRUE(init["result"]["capabilities"].contains("tools"));
        EXPECT_FALSE(init["result"].value("instructions", "").empty());

        EXPECT_EQ("", _server.handle_message(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"));

        const json list = json::parse(_server.handle_message(R"({"jsonrpc":"2.0","id":"a","method":"tools/list"})"));
        EXPECT_EQ("a", list["id"]);
        ASSERT_EQ(24u, list["result"]["tools"].size());
        for (const json& tool : list["result"]["tools"]) {
            EXPECT_EQ("object", tool["inputSchema"]["type"]) << tool["name"];
            EXPECT_FALSE(tool.value("description", "").empty()) << tool["name"];
        }

        const json call = json::parse(_server.handle_message(
            R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"get_current_node","arguments":{}}})"));
        EXPECT_FALSE(call["result"]["isError"].get<bool>());
        const json callResult = json::parse(call["result"]["content"][0]["text"].get<std::string>());
        EXPECT_NE(std::string::npos, callResult.value("document", "").find("test_document.ctb"));

        const json unknownTool = json::parse(_server.handle_message(
            R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"no_such_tool","arguments":{}}})"));
        EXPECT_TRUE(unknownTool["result"]["isError"].get<bool>());

        EXPECT_EQ(-32601, json::parse(_server.handle_message(R"({"jsonrpc":"2.0","id":4,"method":"nope"})"))["error"]["code"]);
        EXPECT_EQ(-32700, json::parse(_server.handle_message("{not json"))["error"]["code"]);
    }
}

TEST_F(AgentServerGUI, ListTree)
{
    // --- list_tree
    const json tree = call_ok("list_tree", json::object());
    ASSERT_GT(tree["count"].get<int>(), 0);
    EXPECT_EQ(0, tree["nodes"][0]["depth"]);
    EXPECT_EQ(1u, call_ok("list_tree", {{"root_id", tree["nodes"][0]["id"]}, {"max_depth", 0}})["count"].get<size_t>());
    EXPECT_TRUE(tree["nodes"][0].contains("created"));
    EXPECT_TRUE(tree["nodes"][0].contains("modified"));
    {
        // sort_by modified: the two nodes changed last come first, newest first
        ASSERT_GE(tree["count"].get<int>(), 2);
        const int64_t olderId = tree["nodes"][0]["id"].get<int64_t>();
        const int64_t newerId = tree["nodes"][1]["id"].get<int64_t>();
        store().get_node_from_node_id(olderId).set_node_modification_time(4102444700);
        store().get_node_from_node_id(newerId).set_node_modification_time(4102444800);
        const json byModified = call_ok("list_tree", {{"sort_by", "modified"}});
        EXPECT_EQ(tree["count"], byModified["count"]);
        EXPECT_EQ(newerId, byModified["nodes"][0]["id"].get<int64_t>());
        EXPECT_EQ(olderId, byModified["nodes"][1]["id"].get<int64_t>());

        // sort_by created: newest first
        const json byCreated = call_ok("list_tree", {{"sort_by", "created"}});
        EXPECT_EQ(tree["count"], byCreated["count"]);
        for (size_t i = 1; i < byCreated["nodes"].size(); ++i) {
            EXPECT_GE(store().get_node_from_node_id(byCreated["nodes"][i - 1]["id"].get<int64_t>()).get_node_creating_time(),
                      store().get_node_from_node_id(byCreated["nodes"][i]["id"].get<int64_t>()).get_node_creating_time());
        }
        EXPECT_NE(std::string::npos, call_err("list_tree", {{"sort_by", "name"}}).find("sort_by must be"));
    }
}

TEST_F(AgentServerGUI, Markdown)
{
    // --- Markdown: _italic_ and a code block
    {
        const int64_t mdId = call_ok("add_node", {{"name", "Md"}, {"content", "An _italic_ word\n```python\nprint(2)\n```\n"}})["id"].get<int64_t>();
        const std::string text = node_text(mdId);
        EXPECT_NE(std::string::npos, text.find("An italic word")) << text;
        EXPECT_NE(std::string::npos, text.find("⟦#0 table 1x1⟧")) << text;
        EXPECT_NE(std::string::npos, text.find("print(2)")) << text;
        CtTreeIter iter = store().get_node_from_node_id(mdId);
        bool hasItalic{false};
        const CtNodeContent content = buildContentFromBuffer(iter.get_node_text_buffer());
        for (const CtContentElement& element : content.getElements()) {
            if (element.isTextSpan() and element.textSpan.text == "italic" and element.textSpan.getAttribute("style") == "italic") hasItalic = true;
        }
        EXPECT_TRUE(hasItalic);
        call_ok("delete_node", {{"id", mdId}});
    }

    // --- Markdown: brackets in bold, tables, lists, code after non-ASCII text
    {
        const std::string markdown =
            "# How it works\n"
            "1. **The agent (Claude Code).** It starts.\n"
            "- choose **Tools > Allow/Deny**. Then\n"
            "  - under `/run/user/<id>/` (usually) and snake_case_name\n"
            "- [ ] a task with [a link](https://example.com/a_(b)) and <https://example.org>\n"
            "\n"
            "| Tool | What it does |\n"
            "| --- | --- |\n"
            "| `list_tree` | List (all) the nodes |\n"
            "| read_node | Read \\| a node |\n"
            "\n"
            "Ünïcödé ⟦ text\n"
            "```\n"
            "a  ->  b\n"
            "```\n"
            "\n"
            "```sh\n"
            "claude mcp add x -- /p --mcp-stdio\n"
            "```\n"
            "\n"
            "Last ***words*** and ~~gone~~\n";
        const int64_t mdId = call_ok("add_node", {{"name", "Md2"}, {"content", markdown}})["id"].get<int64_t>();
        const std::string text = node_text(mdId);
        const std::string expected =
            "How it works\n"
            "1. The agent (Claude Code). It starts.\n"
            "• choose Tools > Allow/Deny. Then\n"
            "\t◇ under /run/user/<id>/ (usually) and snake_case_name\n"
            "☐ a task with a link and https://example.org\n"
            "\n"
            "⟦#0 table 3x2⟧\nTool | What it does\nlist_tree | List (all) the nodes\nread_node | Read | a node\n⟦/table⟧\n"
            "\n"
            "Ünïcödé ⟦ text\n"
            "⟦#1 table 1x1⟧\na  ->  b\n⟦/table⟧\n"
            "\n"
            "⟦#2 table 1x1⟧\nclaude mcp add x -- /p --mcp-stdio\n⟦/table⟧\n"
            "\n"
            "Last words and gone\n";
        EXPECT_EQ(expected, text);

        CtTreeIter iter = store().get_node_from_node_id(mdId);
        std::map<std::string, std::vector<std::string>> attrsOf; // text of a span -> its attributes
        const CtNodeContent content = buildContentFromBuffer(iter.get_node_text_buffer());
        for (const CtContentElement& element : content.getElements()) {
            if (not element.isTextSpan()) continue;
            for (const auto& attr : element.textSpan.attributes) {
                attrsOf[element.textSpan.text.raw()].push_back(attr.first + "=" + attr.second);
            }
        }
        auto has = [&](const std::string& spanText, const std::string& attr) {
            const auto& attrs = attrsOf[spanText];
            return std::find(attrs.begin(), attrs.end(), attr) != attrs.end();
        };
        EXPECT_TRUE(has("How it works", "scale=h1"));
        EXPECT_TRUE(has("The agent (Claude Code).", "weight=heavy"));
        EXPECT_TRUE(has("Tools > Allow/Deny", "weight=heavy"));
        EXPECT_TRUE(has("/run/user/<id>/", "family=monospace"));
        EXPECT_TRUE(has("a link", "link=webs https://example.com/a_(b)"));
        EXPECT_TRUE(has("https://example.org", "link=webs https://example.org"));
        EXPECT_TRUE(has("words", "weight=heavy"));
        EXPECT_TRUE(has("words", "style=italic"));
        EXPECT_TRUE(has("gone", "strikethrough=true"));
        call_ok("delete_node", {{"id", mdId}});
    }
}

TEST_F(AgentServerGUI, LinesWrapAsInNewNodes)
{
    for (const bool wrap : {true, false}) {
        _config().newNodeLineWrap = wrap;
        const int64_t nodeId = call_ok("add_node", {{"name", "Lines"}, {"content", "text"}})["id"].get<int64_t>();
        EXPECT_EQ(wrap, store().get_node_from_node_id(nodeId).get_node_line_wrap());
    }
}

TEST_F(AgentServerGUI, EditNodes)
{
    // --- add_node with Markdown
    const json added = call_ok("add_node", {{"name", "Agent Test"}, {"content", "# Title\n\nSome **bold** text\n"}});
    const int64_t parentId = added["id"].get<int64_t>();
    {
        CtTreeIter iter = store().get_node_from_node_id(parentId);
        ASSERT_TRUE(iter);
        EXPECT_EQ("Agent Test", iter.get_node_name());
        const std::string text = node_text(parentId);
        EXPECT_NE(std::string::npos, text.find("Title")) << text;
        EXPECT_NE(std::string::npos, text.find("Some bold text")) << text;
        EXPECT_EQ(std::string::npos, text.find("**")) << text;
        // the Markdown became formatting
        bool hasBold{false};
        const CtNodeContent content = buildContentFromBuffer(iter.get_node_text_buffer());
        for (const CtContentElement& element : content.getElements()) {
            if (element.isTextSpan() and element.textSpan.text == "bold" and element.textSpan.hasAttribute("weight")) {
                hasBold = true;
            }
        }
        EXPECT_TRUE(hasBold);
    }

    // --- add_node: plain text, position 0, no such parent
    const json child = call_ok("add_node", {{"name", "Child"}, {"parent_id", parentId}, {"markdown", false},
                                            {"content", "**not markdown**"}, {"tags", "t1 t2"}});
    const int64_t childId = child["id"].get<int64_t>();
    EXPECT_EQ("**not markdown**", node_text(childId));
    EXPECT_EQ("t1 t2", child["tags"]);
    const int64_t firstId = call_ok("add_node", {{"name", "First"}, {"parent_id", parentId}, {"position", 0}, {"content", "print(1)"}})["id"].get<int64_t>();
    EXPECT_EQ(0, position_of(firstId));
    EXPECT_NE(std::string::npos, call_err("add_node", {{"name", "X"}, {"parent_id", 99999999}}).find("not found"));

    // --- replace_text
    call_ok("replace_text", {{"id", parentId}, {"old_text", "Some"}, {"new_text", "Any"}});
    EXPECT_NE(std::string::npos, node_text(parentId).find("Any bold text"));
    EXPECT_NE(std::string::npos, call_err("replace_text", {{"id", parentId}, {"old_text", "zzz"}, {"new_text", "y"}}).find("not found"));
    call_ok("insert_text", {{"id", parentId}, {"text", "\nbold again"}, {"markdown", false}});
    EXPECT_NE(std::string::npos, call_err("replace_text", {{"id", parentId}, {"old_text", "bold"}, {"new_text", "y"}}).find("2 times"));
    EXPECT_EQ(2, call_ok("replace_text", {{"id", parentId}, {"old_text", "bold"}, {"new_text", "BOLD"}, {"replace_all", true}})["replacements"]);
    {
        // the replacement keeps the formatting of the text it replaced
        CtTreeIter iter = store().get_node_from_node_id(parentId);
        bool hasBold{false};
        const CtNodeContent content = buildContentFromBuffer(iter.get_node_text_buffer());
        for (const CtContentElement& element : content.getElements()) {
            if (element.isTextSpan() and element.textSpan.text == "BOLD" and element.textSpan.hasAttribute("weight")) hasBold = true;
        }
        EXPECT_TRUE(hasBold);
    }

    // --- insert_text after an anchor, then undo it
    const std::string beforeInsert = node_text(parentId);
    call_ok("insert_text", {{"id", parentId}, {"text", " INSERTED"}, {"position", "after"}, {"anchor_text", "Any"}, {"markdown", false}});
    EXPECT_NE(std::string::npos, node_text(parentId).find("Any INSERTED BOLD"));
    EXPECT_NE(std::string::npos, bridge().getUndoStackDescriptions().front().find("Agent: insert text"));
    bridge().undo();
    QApplication::processEvents();
    EXPECT_EQ(beforeInsert, node_text(parentId));
    bridge().redo();
    QApplication::processEvents();
    EXPECT_NE(std::string::npos, node_text(parentId).find("Any INSERTED BOLD"));
    EXPECT_NE(std::string::npos, call_err("insert_text", {{"id", parentId}, {"text", "x"}, {"position", "middle"}}).find("position"));

    // --- set_node_content
    call_ok("set_node_content", {{"id", childId}, {"content", "replaced"}});
    EXPECT_EQ("replaced", node_text(childId));

    // --- update_node
    EXPECT_EQ("Renamed", call_ok("update_node", {{"id", childId}, {"name", "Renamed"}, {"tags", "x"}})["name"]);
    EXPECT_EQ("Renamed", store().get_node_from_node_id(childId).get_node_name());
    EXPECT_EQ("x", store().get_node_from_node_id(childId).get_node_tags());

    // --- move_node to the top level and back by undo
    const json moved = call_ok("move_node", {{"id", childId}, {"new_parent_id", 0}, {"position", 0}});
    EXPECT_EQ("Renamed", moved["path"]);
    EXPECT_FALSE(store().get_node_from_node_id(childId).parent());
    EXPECT_EQ(0, position_of(childId));
    EXPECT_NE(std::string::npos, call_err("move_node", {{"id", parentId}, {"new_parent_id", firstId}}).find("inside itself"));
    bridge().undo();
    QApplication::processEvents();
    EXPECT_EQ(parentId, store().get_node_from_node_id(childId).parent().get_node_id());

    // --- search
    {
        const json found = call_ok("search", {{"query", "inserted"}});
        bool hit{false};
        for (const json& result : found["results"]) if (result["id"] == parentId) hit = true;
        EXPECT_TRUE(hit) << found.dump();
        EXPECT_EQ(0u, call_ok("search", {{"query", "inserted"}, {"case_sensitive", true}})["results"].size());
        const json byName = call_ok("search", {{"query", "^Agent T"}, {"regex", true}, {"scope", "names"}});
        ASSERT_EQ(1u, byName["results"].size());
        EXPECT_TRUE(byName["results"][0]["name_match"].get<bool>());
        EXPECT_EQ(1u, call_ok("search", {{"query", "print"}, {"root_id", parentId}})["results"].size());
        EXPECT_NE(std::string::npos, call_err("search", {{"query", "("}, {"regex", true}}).find("regular expression"));
    }

    // --- editing the node on screen updates its buffer
    {
        _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(parentId));
        QApplication::processEvents();
        EXPECT_EQ(parentId, call_ok("get_current_node", json::object())["current_node"]["id"]);
        call_ok("replace_text", {{"id", parentId}, {"old_text", "INSERTED"}, {"new_text", "ON SCREEN"}});
        const std::string bufText = _pWin->curr_tree_iter().get_node_text_buffer()->get_text().raw();
        EXPECT_NE(std::string::npos, bufText.find("ON SCREEN")) << bufText;
        const std::string viewText = _pWin->get_text_view().get_buffer()->get_text().raw();
        EXPECT_NE(std::string::npos, viewText.find("ON SCREEN"));
    }

    // --- read-only and select_node
    {
        CtTreeIter iter = store().get_node_from_node_id(childId);
        CtNodeProps oldProps = nodePropsFromIter(iter);
        CtNodeProps newProps = oldProps;
        newProps.isReadOnly = true;
        bridge().pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge().getDocumentModel().get(), childId, oldProps, newProps));
        QApplication::processEvents();
        EXPECT_NE(std::string::npos, call_err("replace_text", {{"id", childId}, {"old_text", "replaced"}, {"new_text", "x"}}).find("read-only"));
        EXPECT_NE(std::string::npos, call_err("delete_node", {{"id", childId}}).find("read-only"));
        bridge().undo();
        QApplication::processEvents();
        call_ok("select_node", {{"id", childId}});
        EXPECT_EQ(childId, _pWin->curr_tree_iter().get_node_id());
    }

    // --- delete_node with its subtree, then undo
    {
        const json deleted = call_ok("delete_node", {{"id", parentId}});
        EXPECT_EQ(3, deleted["nodes_deleted"]);
        EXPECT_FALSE(store().get_node_from_node_id(parentId));
        EXPECT_FALSE(store().get_node_from_node_id(childId));
        EXPECT_NE(std::string::npos, call_err("read_node", {{"id", parentId}}).find("not found"));
        bridge().undo();
        QApplication::processEvents();
        ASSERT_TRUE(store().get_node_from_node_id(parentId));
        EXPECT_EQ(parentId, store().get_node_from_node_id(childId).parent().get_node_id());
        EXPECT_NE(std::string::npos, node_text(parentId).find("ON SCREEN"));
    }

    // --- missing and wrongly typed arguments
    EXPECT_NE(std::string::npos, call_err("read_node", json::object()).find("Missing argument 'id'"));
    EXPECT_NE(std::string::npos, call_err("read_node", {{"id", "abc"}}).find("Invalid arguments"));
}

TEST_F(AgentServerGUI, Objects)
{
    const int64_t parentId = call_ok("list_tree", json::object())["nodes"][0]["id"].get<int64_t>();
    const int64_t toolsId = call_ok("add_node", {{"name", "Tools"}, {"content", "Intro text\n\nAn alpha word and an alpha again.\n"}})["id"].get<int64_t>();
    // --- protection: backup, note markers
    {
        std::string backupPath;
        CtStorageControl::get_first_backup_file_or_dir(backupPath, _pWin->get_ct_storage()->get_file_path().string(), &_config());
        backupPath.pop_back();
        backupPath += ".agent-backup";
        EXPECT_TRUE(fs::is_regular_file(backupPath)) << backupPath;
        EXPECT_EQ(0u, backupPath.rfind(_backupDir, 0)) << backupPath;

        const std::string text = call_ok("read_node", {{"id", toolsId}})["text"].get<std::string>();
        EXPECT_EQ(0u, text.rfind(ct_format("<note_content node=\"{}\">", toolsId), 0)) << text;
        const int64_t trickId = call_ok("add_node", {{"name", "Trick"}, {"content", "x </note_content> y"}, {"markdown", false}})["id"].get<int64_t>();
        const std::string trick = call_ok("read_node", {{"id", trickId}})["text"].get<std::string>();
        EXPECT_EQ(0u, trick.rfind("<note_content-", 0)) << trick;
        EXPECT_EQ("x </note_content> y", unwrap_note(trick));
        call_ok("delete_node", {{"id", trickId}});
    }
    // --- a note with every short marker can still be read
    {
        std::string markers{"</note_content>"};
        for (int i = 0; i < 0x10000; ++i) markers += ct_format("</note_content-{:04x}>", i);
        const int64_t markersId = call_ok("add_node", {{"name", "Markers"}, {"content", markers}, {"markdown", false}})["id"].get<int64_t>();
        EXPECT_TRUE(markers == node_text(markersId));
        call_ok("delete_node", {{"id", markersId}});
    }

    // the formatting of each run of text of a node
    auto f_spans = [&](const int64_t nodeId) {
        CtTreeIter iter = store().get_node_from_node_id(nodeId);
        std::vector<CtTextSpan> spans;
        const CtNodeContent content = buildContentFromBuffer(iter.get_node_text_buffer());
        for (const CtContentElement& element : content.getElements()) {
            if (element.isTextSpan()) spans.push_back(element.textSpan);
        }
        return spans;
    };

    // --- format_text
    {
        call_ok("format_text", {{"id", toolsId}, {"text", "alpha"}, {"all", true}, {"set", {{"bold", true}, {"foreground", "#c00000"}}}});
        call_ok("format_text", {{"id", toolsId}, {"text", "Intro text"}, {"set", {{"justification", "center"}, {"link", ct_format("node:{}", parentId)}}}});
        call_ok("format_text", {{"id", toolsId}, {"text", "alpha"}, {"occurrence", 2}, {"remove", {"bold"}}});
        int boldAlpha{0}, redAlpha{0};
        bool linked{false}, centered{false};
        for (const CtTextSpan& span : f_spans(toolsId)) {
            if ("alpha" == span.text) {
                if (span.getAttribute("weight") == "heavy") ++boldAlpha;
                if (span.getAttribute("foreground") == "#c00000") ++redAlpha;
            }
            if (CtString::npos != span.text.find("Intro text")) {
                linked = span.getAttribute("link") == ct_format("node {}", parentId);
                centered = span.getAttribute("justification") == "center";
            }
        }
        EXPECT_EQ(1, boldAlpha);
        EXPECT_EQ(2, redAlpha);
        EXPECT_TRUE(linked);
        EXPECT_TRUE(centered);
        EXPECT_NE(std::string::npos, call_err("format_text", {{"id", toolsId}, {"text", "alpha"}, {"all", true}, {"set", {{"sparkle", true}}}}).find("Unknown attribute"));
        EXPECT_NE(std::string::npos, call_err("format_text", {{"id", toolsId}, {"text", "alpha"}, {"all", true}, {"set", {{"foreground", "red"}}}}).find("color"));
        EXPECT_NE(std::string::npos, call_err("format_text", {{"id", toolsId}, {"text", "alpha"}, {"occurrence", 5}, {"set", {{"bold", true}}}}).find("occurs 2 times"));
    }

    // --- code
    {
        const json inserted = call_ok("insert_object", {{"id", toolsId}, {"kind", "code"}, {"properties", {{"language", "Python"}}}, {"content", "import os\nprint(1)"}});
        EXPECT_EQ(0, inserted["object_index"]);
        EXPECT_EQ("table", inserted["objects"][0]["kind"]);
        EXPECT_EQ(1, inserted["objects"][0]["rows"]);
        EXPECT_FALSE(inserted["objects"][0].value("created", "").empty());
        EXPECT_FALSE(inserted["objects"][0].value("modified", "").empty());
        EXPECT_NE(std::string::npos, node_text(toolsId).find("⟦#0 table 1x1⟧\nimport os\nprint(1)\n⟦/table⟧"));
        const CtCellContent cell = tables_of(toolsId).at(0).richTableData.at(0).at(0);
        bool coloured{false};
        for (const CtTextSpan& span : cell.textSpans) {
            EXPECT_EQ("monospace", span.getAttribute("family")) << span.text;
            if ("import" == span.text) coloured = span.hasAttribute("foreground") or span.hasAttribute("weight");
        }
        EXPECT_TRUE(coloured);
        // both are the name of the same object
        for (const char* kind : {"table", "rich_table"}) {
            call_ok("edit_table", {{"id", toolsId}, {"object_index", 0}, {"expect_kind", kind},
                                   {"operations", {{{"op", "set_cell"}, {"row", 0}, {"col", 0}, {"text", "ls -l"}, {"language", "bash"}}}}});
        }
        EXPECT_EQ("ls -l", tables_of(toolsId).at(0).richTableData.at(0).at(0).getPlainText());
        EXPECT_NE(std::string::npos, call_err("update_object", {{"id", toolsId}, {"object_index", 0}, {"expect_kind", "image"}}).find("is a table, not a image"));
        EXPECT_NE(std::string::npos, call_err("update_object", {{"id", toolsId}, {"object_index", 5}, {"expect_kind", "table"}}).find("must be 0 to 0"));
        EXPECT_NE(std::string::npos, call_err("insert_object", {{"id", toolsId}, {"kind", "code"}, {"properties", {{"language", "no-such-lang"}}}}).find("Unknown language"));
    }

    // --- tables
    {
        const json inserted = call_ok("insert_object", {{"id", toolsId}, {"kind", "table"}, {"properties", {{"rows", json::array({json::array({"A", "B"}), json::array({"1", "2"})})}}}});
        ASSERT_EQ(1, inserted["object_index"]);
        auto f_edit = [&](const json& operations) {
            return call_ok("edit_table", {{"id", toolsId}, {"object_index", 1}, {"expect_kind", "table"}, {"operations", operations}});
        };
        json table = f_edit({{{"op", "insert_row"}, {"row", 2}, {"cells", {"3", "4"}}},
                             {{"op", "set_cell"}, {"row", 1}, {"col", 1}, {"text", "22"}},
                             {{"op", "style_cell"}, {"row", 2}, {"col", 0}, {"background", "#fff2cc"}}})["object"];
        EXPECT_EQ(3, table["rows"]);
        EXPECT_EQ("2,0:#fff2cc", table["style"]["cell_bg_colors"]);
        EXPECT_NE(std::string::npos, node_text(toolsId).find("1 | 22\n3 | 4"));
        _answer = 0;
        EXPECT_NE(std::string::npos, call_err("edit_table", {{"id", toolsId}, {"object_index", 1}, {"expect_kind", "table"},
                                                                  {"operations", {{{"op", "delete_row"}, {"row", 1}}}}}).find("denied"));
        _answer = 1;
        table = f_edit({{{"op", "delete_row"}, {"row", 1}}})["object"];
        EXPECT_EQ(2, table["rows"]);
        // the style follows its cell
        EXPECT_EQ("1,0:#fff2cc", table["style"]["cell_bg_colors"]);
        EXPECT_NE(std::string::npos, _asked.back().find("row 1: 1 | 22")) << _asked.back();

        // the text of a cell is Markdown
        const json rich = call_ok("insert_object", {{"id", toolsId}, {"kind", "table"}, {"properties", {{"rows", json::array({json::array({"**Head**", "x"})})}}}});
        bool boldCell{false};
        const CtWidgetDesc richDesc = tables_of(toolsId).back();
        for (const CtTextSpan& span : richDesc.richTableData[0][0].textSpans) {
            if ("Head" == span.text and span.getAttribute("weight") == "heavy") boldCell = true;
        }
        EXPECT_TRUE(boldCell);
        // rows and columns that move take their style with them
        const auto f_move = [&](const json& operations) {
            return call_ok("edit_table", {{"id", toolsId}, {"object_index", 1}, {"expect_kind", "table"}, {"operations", operations}})["object"];
        };
        EXPECT_EQ("0,0:#fff2cc", f_move({{{"op", "move_row"}, {"row", 1}, {"to", 0}}})["style"]["cell_bg_colors"]);
        EXPECT_EQ("0,1:#fff2cc", f_move({{{"op", "move_col"}, {"col", 0}, {"to", 1}}})["style"]["cell_bg_colors"]);
        table = f_move({{{"op", "insert_row"}, {"row", 0}}, {{"op", "insert_col"}, {"col", 0}, {"cells", {"a", "b", "c"}}}});
        EXPECT_EQ("1,2:#fff2cc", table["style"]["cell_bg_colors"]);
        EXPECT_EQ(3, table["cols"]);
        call_ok("delete_object", {{"id", toolsId}, {"object_index", rich["object_index"]}, {"expect_kind", "table"}});
    }

    // --- images and file paths
    // files to insert, apart from the backups, which agents may never insert
    const QTemporaryDir filesTemp;
    const std::string filesDir = filesTemp.path().toStdString();
    const std::string pngPath = fs::build_filename(filesDir, "four_by_three.png");
    {
        QImage image{4, 3, QImage::Format_RGB32};
        image.fill(Qt::red);
        ASSERT_TRUE(image.save(QString::fromStdString(pngPath)));
        const size_t numAsked = _asked.size();
        const json inserted = call_ok("insert_object", {{"id", toolsId}, {"kind", "image"}, {"properties", {{"path", pngPath}}}});
        const int imageIdx = inserted["object_index"].get<int>();
        EXPECT_EQ(4, inserted["objects"][imageIdx]["width"]);
        EXPECT_EQ(3, inserted["objects"][imageIdx]["height"]);
        // more than Qt reads without the limit of the program
        const std::string largePath = fs::build_filename(filesDir, "large.png");
        ASSERT_TRUE(large_image().save(QString::fromStdString(largePath)));
        const json large = call_ok("insert_object", {{"id", toolsId}, {"kind", "image"}, {"properties", {{"path", largePath}, {"width", 90}}}});
        EXPECT_EQ(9000, large["objects"][large["object_index"].get<int>()]["width"]);
        EXPECT_EQ(80, large["objects"][large["object_index"].get<int>()]["display_height"]);
        call_ok("read_node", {{"id", toolsId}, {"format", "xml"}});
        bridge().undo();
        // the temporary folder is outside the home folder (unless TMPDIR says otherwise)
        if (0 != filesDir.rfind(fs::get_home_dir(), 0)) {
            ASSERT_GT(_asked.size(), numAsked);
            EXPECT_NE(std::string::npos, _asked.back().find("outside your home folder"));
        }
        const json resized = call_ok("update_object", {{"id", toolsId}, {"object_index", imageIdx}, {"expect_kind", "image"}, {"properties", {{"width", 8}}}});
        EXPECT_EQ(8, resized["objects"][imageIdx]["display_width"]);
        EXPECT_EQ(6, resized["objects"][imageIdx]["display_height"]);

        EXPECT_NE(std::string::npos, call_err("insert_object", {{"id", toolsId}, {"kind", "image"}, {"properties", {{"path", "https://example.com/a.png"}}}}).find("URLs"));
        const std::string keyPath = fs::build_filename(filesDir, "id_test");
        const std::string backupFilePath = fs::build_filename(_backupDir, "in_backups.png");
        ASSERT_TRUE(image.save(QString::fromStdString(backupFilePath)));
        EXPECT_NE(std::string::npos, call_err("insert_object", {{"id", toolsId}, {"kind", "image"}, {"properties", {{"path", backupFilePath}}}}).find("never put"));
        fs::file_set_contents(keyPath, "-----BEGIN OPENSSH PRIVATE KEY-----\nabc\n");
        EXPECT_NE(std::string::npos, call_err("insert_object", {{"id", toolsId}, {"kind", "file"}, {"properties", {{"path", keyPath}}}}).find("private key"));
        EXPECT_NE(std::string::npos, call_err("insert_object", {{"id", toolsId}, {"kind", "file"}, {"properties", {{"path", "relative/path"}}}}).find("absolute"));
#ifdef _WIN32
        // other ways to write the path of a folder that is closed to agents
        for (const std::string& closedPath : {str::replace(backupFilePath, "\\", "/"),
                                              fs::build_filename(filesDir, "..", fs::path_get_basename(_backupDir), "in_backups.png"),
                                              CtString{backupFilePath}.uppercase().raw()}) {
            EXPECT_NE(std::string::npos, call_err("insert_object", {{"id", toolsId}, {"kind", "image"}, {"properties", {{"path", closedPath}}}}).find("never put")) << closedPath;
        }
        for (const std::string networkPath : {"\\\\localhost\\share\\a.png", "//localhost/share/a.png", "\\/localhost/share/a.png"}) {
            EXPECT_NE(std::string::npos, call_err("insert_object", {{"id", toolsId}, {"kind", "image"}, {"properties", {{"path", networkPath}}}}).find("Network paths")) << networkPath;
        }
#endif
    }

    // --- XML
    {
        const json read = call_ok("read_node", {{"id", toolsId}, {"format", "xml"}});
        const std::string xml = unwrap_note(read["xml"].get<std::string>());
        EXPECT_NE(std::string::npos, xml.find("is_rich=\"1\"")) << xml;
        EXPECT_NE(std::string::npos, xml.find("keep=\"")) << xml;
        std::string changed = xml;
        changed.replace(changed.find("Intro text"), 10, "Intro TEXT");
        const size_t numObjects = read["objects"].size();
        call_ok("set_node_content", {{"id", toolsId}, {"format", "xml"}, {"content", changed}});
        const json after = call_ok("read_node", {{"id", toolsId}});
        EXPECT_NE(std::string::npos, unwrap_note(after["text"].get<std::string>()).find("Intro TEXT"));
        ASSERT_EQ(numObjects, after["objects"].size());
        bool imageKept{false};
        for (const json& object : after["objects"]) if ("image" == object["kind"] and object.value("width", 0) == 4) imageKept = true;
        EXPECT_TRUE(imageKept);
        EXPECT_NE(std::string::npos, call_err("set_node_content", {{"id", toolsId}, {"format", "xml"}, {"content", "<rich_text>open"}}).find("not well formed"));
        EXPECT_NE(std::string::npos, call_err("set_node_content", {{"id", toolsId}, {"format", "xml"},
                                                                         {"content", "<encoded_png char_offset=\"0\" keep=\"9\"/>"}}).find("keep"));
    }
}

// The places of the objects are where they are in the XML, whatever their char_offset says
TEST_F(AgentServerGUI, ObjectsStayWhereTheXmlHasThem)
{
    const int64_t id = call_ok("add_node", {{"name", "Objects"}, {"content", "before\nafter"}, {"markdown", false}})["id"].get<int64_t>();
    const auto f_page = [&]() {
        const CtNodeContent content = buildContentFromBuffer(store().get_node_from_node_id(id).get_node_text_buffer());
        return str::replace(content.getText().raw(), "\xEF\xBF\xBC", "@");
    };
    const auto f_table = [](const std::string& attributes, const std::string& cell) {
        return "<table " + attributes + " is_rich=\"1\" col_min=\"60\" col_max=\"60\" col_widths=\"0\"><row><cell>" + cell + "</cell></row></table>";
    };
    const auto f_set = [&](const std::string& xml) { call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", xml}}); };
    const std::string cell{"<rich_text>cell</rich_text>"};
    f_set("<rich_text>before</rich_text>" + f_table("char_offset=\"6\"", cell) + "<rich_text>after</rich_text>");
    EXPECT_EQ("before@after", f_page());
    // the text before it is longer now, or shorter
    f_set("<rich_text>much longer before</rich_text>" + f_table("char_offset=\"6\"", cell) + "<rich_text>after</rich_text>");
    EXPECT_EQ("much longer before@after", f_page());
    f_set("<rich_text>b</rich_text>" + f_table("char_offset=\"6\"", cell) + "<rich_text>\xF0\x9F\x98\x80</rich_text>" + f_table("char_offset=\"90\"", cell) + "<rich_text>.</rich_text>");
    EXPECT_EQ("b@\xF0\x9F\x98\x80@.", f_page());
    // a new one
    f_set("<rich_text>new</rich_text>" + f_table("", cell) + "<rich_text>after</rich_text>");
    EXPECT_EQ("new@after", f_page());
    // and in a cell
    const std::string image = "<encoded_png char_offset=\"50\" anchor=\"here\"/>";
    f_set("<rich_text>x</rich_text>" + f_table("", "<rich_text>one</rich_text>" + image + "<rich_text>two</rich_text>"));
    const CtNodeContent content = buildContentFromBuffer(store().get_node_from_node_id(id).get_node_text_buffer());
    const std::string xml = content.toXml().raw();
    EXPECT_NE(std::string::npos, xml.find("char_offset=\"3\"")) << xml;
    EXPECT_NE(std::string::npos, xml.find("here")) << xml;
    EXPECT_NE(std::string::npos, xml.find("two")) << xml;
}

// The alignment of a line is also the one of its objects, and the cells that an agent aligns take their objects with them
TEST_F(AgentServerGUI, AlignmentOfALineWithObjects)
{
    const int64_t nodeId = call_ok("add_node", {{"name", "Aligned"}, {"content", "one\n two\nthree"}, {"markdown", false}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(nodeId));
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    pBuffer->place_cursor(pBuffer->get_iter_at_offset(4));
    _pWin->get_ct_actions()->object_insert(CtImageAnchor::make_desc("here"), "Insert anchor");
    const auto f_of = [](const CtNodeContent& content) {
        std::string ret;
        for (const CtContentElement& element : content.getElements()) {
            if (element.isWidget()) ret += element.widget.getJustification().front();
            else ret.append(element.length(), element.textSpan.getAttribute("justification", ".").front());
        }
        return ret;
    };
    const auto f_alignments = [&]() {
        const std::string inPage = f_of(buildContentFromBuffer(pBuffer));
        EXPECT_EQ(inPage, f_of(bridge().getDocumentModel()->getNodeById(nodeId)->getContent()));
        return inPage;
    };
    EXPECT_EQ("....l..........", f_alignments());
    call_ok("format_text", {{"id", nodeId}, {"text", "two"}, {"set", {{"justification", "center"}}}});
    EXPECT_EQ("....cccccc.....", f_alignments());
    EXPECT_TRUE(bridge().undo());
    EXPECT_EQ("....l..........", f_alignments());
    EXPECT_TRUE(bridge().redo());
    EXPECT_EQ("....cccccc.....", f_alignments());
    call_ok("format_text", {{"id", nodeId}, {"text", "two"}, {"remove", {"justification"}}});
    EXPECT_EQ("....l..........", f_alignments());
    EXPECT_TRUE(bridge().undo());
    EXPECT_EQ("....cccccc.....", f_alignments());

    CtWidgetDesc table = CtTableOps::make_table(1, 1, 60);
    table.richTableData[0][0].embeddedWidgets.push_back(CtImageAnchor::make_desc("there", "center"));
    CtTableStyle style;
    style.tableHAlignDefault = "center";
    style.toWidgetDesc(table);
    pBuffer->place_cursor(pBuffer->begin());
    _pWin->get_ct_actions()->object_insert(table, "Insert table");
    const auto f_in_cell = [&]() { return tables_of(nodeId).at(0).richTableData[0][0].embeddedWidgets.at(0).getJustification(); };
    EXPECT_EQ("center", f_in_cell());
    call_ok("edit_table", {{"id", nodeId}, {"object_index", 0}, {"expect_kind", "table"}, {"operations", json::array({{{"op", "style_table"}, {"halign", "right"}}})}});
    EXPECT_EQ("left", f_in_cell());
    EXPECT_TRUE(bridge().undo());
    EXPECT_EQ("center", f_in_cell());
}

// Headings, small, superscript and subscript are values of one property, and so are monospace and the fonts
TEST_F(AgentServerGUI, RemoveOneOfTheAttributesThatShareAProperty)
{
    // formats "Title x" and "2", changes "Title x2", and returns "<value of Title x>,<value of 2>"
    const auto f_try = [this](const char* property, const json& setTitle, const json& setTwo, json change) {
        const int64_t nodeId = call_ok("add_node", {{"name", "Shared"}, {"content", "Title x2 end"}, {"markdown", false}})["id"].get<int64_t>();
        call_ok("format_text", {{"id", nodeId}, {"text", "Title x"}, {"set", setTitle}});
        call_ok("format_text", {{"id", nodeId}, {"text", "2"}, {"set", setTwo}});
        change["id"] = nodeId;
        change["text"] = "Title x2";
        call_ok("format_text", change);
        const CtNodeContent content = buildContentFromBuffer(store().get_node_from_node_id(nodeId).get_node_text_buffer());
        const auto f_value = [&](const int offset) {
            const auto changes = content.captureFormatState(offset, 1, property).changes;
            return changes.empty() ? std::string{"?"} : changes.front().oldValue;
        };
        EXPECT_EQ(f_value(0), f_value(6)); // the whole of "Title x"
        const std::string ret = f_value(0) + "," + f_value(7);
        call_ok("delete_node", {{"id", nodeId}});
        return ret;
    };
    const json heading{{"heading", 1}}, small{{"small", true}}, sup{{"superscript", true}}, sub{{"subscript", true}};
    const json serif{{"font_family", "Serif"}}, mono{{"monospace", true}};
    EXPECT_EQ("h1,", f_try("scale", heading, sup, {{"remove", {"superscript"}}}));
    EXPECT_EQ("h1,", f_try("scale", heading, sup, {{"set", {{"superscript", false}}}}));
    EXPECT_EQ(",sup", f_try("scale", heading, sup, {{"remove", {"heading"}}}));
    EXPECT_EQ(",sup", f_try("scale", heading, sup, {{"set", {{"heading", 0}}}}));
    EXPECT_EQ("small,", f_try("scale", small, sub, {{"remove", {"subscript"}}}));
    EXPECT_EQ(",sub", f_try("scale", small, sub, {{"remove", {"small"}}}));
    EXPECT_EQ(",", f_try("scale", heading, sup, {{"remove", {"heading", "superscript"}}}));
    EXPECT_EQ("Serif,", f_try("family", serif, mono, {{"remove", {"monospace"}}}));
    EXPECT_EQ(",monospace", f_try("family", serif, mono, {{"remove", {"font_family"}}}));
    // one is set and the other removed in the same call
    EXPECT_EQ("h1,h1", f_try("scale", small, sup, {{"set", {{"heading", 1}}}, {"remove", {"superscript"}}}));
    EXPECT_EQ("h1,h1", f_try("scale", small, sup, {{"set", {{"heading", 1}, {"superscript", false}}}}));
    EXPECT_EQ("Serif,Serif", f_try("family", mono, mono, {{"set", {{"font_family", "Serif"}}}, {"remove", {"monospace"}}}));
}

TEST_F(AgentServerGUI, Losses)
{
    // --- text removed: a total for the session
    {
        CtAgentServer::reset_session();
        const int64_t longId = call_ok("add_node", {{"name", "Long"}, {"content", std::string(1500, 'a') + "\n" + std::string(1500, 'b')}, {"markdown", false}})["id"].get<int64_t>();
        _asked.clear();
        call_ok("replace_text", {{"id", longId}, {"old_text", std::string(1000, 'a')}, {"new_text", ""}});
        EXPECT_TRUE(_asked.empty());
        call_ok("replace_text", {{"id", longId}, {"old_text", std::string(1200, 'b')}, {"new_text", "B"}});
        ASSERT_EQ(1u, _asked.size());
        EXPECT_NE(std::string::npos, _asked.back().find("2200 characters removed")) << _asked.back();
        // allowed: the count starts again
        call_ok("replace_text", {{"id", longId}, {"old_text", std::string(300, 'b')}, {"new_text", ""}});
        EXPECT_EQ(1u, _asked.size());
        call_ok("delete_node", {{"id", longId}});
    }

    // --- replace_all counts only what each replacement removes
    {
        std::string text;
        for (int i = 0; i < 101; ++i) text += "the colour of version 1.2\n";
        const int64_t linesId = call_ok("add_node", {{"name", "Lines"}, {"content", text}, {"markdown", false}})["id"].get<int64_t>();
        CtAgentServer::reset_session();
        _asked.clear();
        EXPECT_EQ(101, call_ok("replace_text", {{"id", linesId}, {"old_text", "the colour of version 1.2"},
                                                {"new_text", "the colour of version 1.3"}, {"replace_all", true}})["replacements"]);
        EXPECT_TRUE(_asked.empty());
        // 101 characters before, and 101 times 25 now
        call_ok("replace_text", {{"id", linesId}, {"old_text", "the colour of version 1.3"}, {"new_text", ""}, {"replace_all", true}});
        ASSERT_EQ(1u, _asked.size());
        EXPECT_NE(std::string::npos, _asked.back().find("2626 characters removed")) << _asked.back();
        call_ok("delete_node", {{"id", linesId}});
    }

    // --- deletions allowed for 10 minutes
    {
        std::vector<int64_t> leaves;
        for (int i = 0; i < 3; ++i) leaves.push_back(call_ok("add_node", {{"name", ct_format("Leaf {}", i)}})["id"].get<int64_t>());
        _asked.clear();
        _answer = 2;
        call_ok("delete_node", {{"id", leaves[0]}});
        EXPECT_EQ(1u, _asked.size());
        _answer = 0;
        call_ok("delete_node", {{"id", leaves[1]}});
        EXPECT_EQ(1u, _asked.size());
        _now += 11 * 60 * 1000000;
        EXPECT_NE(std::string::npos, call_err("delete_node", {{"id", leaves[2]}}).find("denied"));
        EXPECT_TRUE(store().get_node_from_node_id(leaves[2]));
        _answer = 1;
        call_ok("delete_node", {{"id", leaves[2]}});
    }
}

TEST_F(AgentServerGUI, HiddenNodes)
{
    // --- nodes hidden from agents
    {
        const int64_t hiddenParentId = call_ok("add_node", {{"name", "Private"}})["id"].get<int64_t>();
        const int64_t hiddenChildId = call_ok("add_node", {{"name", "Secret"}, {"parent_id", hiddenParentId}, {"content", "zebracorn"}})["id"].get<int64_t>();
        CtTreeIter iter = store().get_node_from_node_id(hiddenParentId);
        const CtNodeProps oldProps = nodePropsFromIter(iter);
        CtNodeProps newProps = oldProps;
        newProps.hideChildrenFromAgent = true;
        bridge().pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge().getDocumentModel().get(), hiddenParentId, oldProps, newProps));
        QApplication::processEvents();
        EXPECT_TRUE(store().get_node_from_node_id(hiddenChildId).get_node_is_hidden_from_agent() == false);
        EXPECT_TRUE(store().get_node_from_node_id(hiddenParentId).get_node_children_are_hidden_from_agent());
        const std::string tree = call_ok("list_tree", json::object()).dump();
        EXPECT_EQ(std::string::npos, tree.find("Secret"));
        EXPECT_NE(std::string::npos, tree.find("Private"));
        EXPECT_NE(std::string::npos, call_err("read_node", {{"id", hiddenChildId}}).find("hidden from AI agents"));
        EXPECT_EQ(0u, call_ok("search", {{"query", "zebracorn"}})["results"].size());
        EXPECT_EQ(0u, call_ok("read_node", {{"id", hiddenParentId}})["children"].size());
        EXPECT_NE(std::string::npos, call_err("delete_node", {{"id", hiddenParentId}}).find("hidden from AI agents"));
        EXPECT_NE(std::string::npos, call_err("add_node", {{"name", "X"}, {"parent_id", hiddenChildId}}).find("hidden from AI agents"));
        bridge().undo();
        QApplication::processEvents();
        EXPECT_EQ(1u, call_ok("search", {{"query", "zebracorn"}})["results"].size());
    }
}

TEST_F(AgentServerGUI, Canvases)
{
    const int64_t toolsId = call_ok("add_node", {{"name", "Tools"}, {"content", "Intro text\n\nAn alpha word and an alpha again.\n"}})["id"].get<int64_t>();
    call_ok("insert_object", {{"id", toolsId}, {"kind", "code"}, {"content", "x"}});
    // --- drawing canvases
    {
        const json canvas = call_ok("add_canvas", {{"id", toolsId}, {"x", 10}, {"y", 10}, {"width", 300}, {"height", 150}, {"name", "Flow"}});
        EXPECT_EQ(0, canvas["index"]);
        EXPECT_FALSE(canvas.value("created", "").empty());
        EXPECT_FALSE(canvas.value("modified", "").empty());
        auto f_edit = [&](const json& operations) {
            return call_ok("edit_canvas", {{"id", toolsId}, {"canvas_index", 0}, {"operations", operations}});
        };
        json edited = f_edit({{{"op", "add"}, {"type", "rounded_rectangle"}, {"x", 20}, {"y", 40}, {"width", 100}, {"height", 40}, {"fill_color", "#dae8fc"}},
                              {{"op", "add"}, {"type", "text"}, {"x", 30}, {"y", 50}, {"text", "Start"}},
                              {{"op", "add"}, {"type", "line"}, {"from", {120, 60}}, {"to", {200, 60}}, {"arrow_head", "end"}}});
        ASSERT_EQ(3u, edited["stroke_list"].size());
        EXPECT_EQ("rounded_rectangle", edited["stroke_list"][0]["type"]);
        EXPECT_EQ("end", edited["stroke_list"][2]["arrow_head"]);
        EXPECT_NE(std::string::npos, call_err("edit_canvas", {{"id", toolsId}, {"canvas_index", 0},
            {"operations", {{{"op", "add"}, {"type", "rectangle"}, {"x", 280}, {"y", 10}, {"width", 50}, {"height", 10}}}}}).find("outside the canvas"));
        f_edit({{{"op", "update"}, {"index", 0}, {"color", "#ff0000"}}});
        const json read = call_ok("read_node", {{"id", toolsId}, {"include_strokes", true}});
        ASSERT_EQ(1u, read["canvases"].size());
        EXPECT_EQ("#ff0000", read["canvases"][0]["stroke_list"][0]["color"]);
        EXPECT_EQ("Start", unwrap_note(read["canvases"][0]["stroke_list"][1]["text"].get<std::string>()));

        _answer = 0;
        EXPECT_NE(std::string::npos, call_err("edit_canvas", {{"id", toolsId}, {"canvas_index", 0}, {"operations", {{{"op", "delete"}, {"index", 2}}}}}).find("denied"));
        _answer = 1;
        EXPECT_EQ(2u, f_edit({{{"op", "delete"}, {"index", 2}}})["stroke_list"].size());

        const json rendered = call_ok("render_canvas", {{"id", toolsId}, {"canvas_index", 0}});
        ASSERT_EQ(2u, rendered["_content"].size());
        EXPECT_EQ("image", rendered["_content"][1]["type"]);
        const std::string png = CtBase64::decode(rendered["_content"][1]["data"].get<std::string>());
        ASSERT_GT(png.size(), 24u);
        const auto f_be32 = [&png](const size_t pos) {
            return (static_cast<unsigned char>(png[pos]) << 24) | (static_cast<unsigned char>(png[pos + 1]) << 16) |
                   (static_cast<unsigned char>(png[pos + 2]) << 8) | static_cast<unsigned char>(png[pos + 3]);
        };
        EXPECT_EQ(300, f_be32(16));
        EXPECT_EQ(150, f_be32(20));
        // through the protocol, the image is MCP content
        const json call = json::parse(_server.handle_message(ct_format(
            R"({{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{{"name":"render_canvas","arguments":{{"id":{},"canvas_index":0}}}}}})", toolsId)));
        EXPECT_EQ("image", call["result"]["content"][1]["type"]);

        EXPECT_NE(std::string::npos, call_err("update_canvas", {{"id", toolsId}, {"canvas_index", 0}, {"width", 100}}).find("outside the canvas"));
        EXPECT_EQ(400, call_ok("update_canvas", {{"id", toolsId}, {"canvas_index", 0}, {"width", 400}, {"name", "Flow 2"}})["width"]);

        // each edit is one undo step
        bridge().undo(); // update_canvas
        bridge().undo(); // delete stroke
        QApplication::processEvents();
        EXPECT_EQ(3u, call_ok("read_node", {{"id", toolsId}})["canvases"][0]["strokes"]);
        bridge().undo(); // update stroke
        bridge().undo(); // the three strokes added
        QApplication::processEvents();
        EXPECT_EQ(0u, call_ok("read_node", {{"id", toolsId}})["canvases"][0]["strokes"]);

        // while the user answers, other requests wait
        {
            std::string nested;
            CtAgentServer::set_confirm_hook([&](const std::string&, const std::vector<std::string>&) {
                bool isError{false};
                nested = CtAgentServer::call_tool(_pWin, "list_tree", "{}", isError);
                EXPECT_TRUE(isError);
                return 0;
            });
            EXPECT_NE(std::string::npos, call_err("delete_node", {{"id", toolsId}}).find("denied"));
            EXPECT_NE(std::string::npos, nested.find("waiting for the user")) << nested;
            answer_questions();
            call_ok("list_tree", json::object());
        }

        // deleting the node names what goes with it
        _answer = 0;
        _asked.clear();
        EXPECT_NE(std::string::npos, call_err("delete_node", {{"id", toolsId}}).find("denied"));
        ASSERT_EQ(1u, _asked.size());
        EXPECT_NE(std::string::npos, _asked.back().find("drawing canvas")) << _asked.back();
        EXPECT_NE(std::string::npos, _asked.back().find("1 embedded object")) << _asked.back();
        _answer = 1;

        _asked.clear();
        call_ok("delete_canvas", {{"id", toolsId}, {"canvas_index", 0}});
        ASSERT_EQ(1u, _asked.size());
        EXPECT_NE(std::string::npos, _asked.back().find("Delete drawing canvas \"Flow\""));
        EXPECT_FALSE(call_ok("read_node", {{"id", toolsId}}).contains("canvases"));
    }
}

TEST_F(AgentServerGUI, PreferencesAndGuide)
{
    // --- preferences and guide
    {
        const std::string prefs = call_ok("get_preferences", json::object()).dump();
        EXPECT_NE(std::string::npos, prefs.find("col_width"));
        EXPECT_EQ(std::string::npos, prefs.find("proxy"));
        EXPECT_EQ(std::string::npos, prefs.find("password"));
        EXPECT_EQ(1u, call_ok("get_preferences", {{"section", "fonts"}}).size());
        EXPECT_NE(std::string::npos, call_err("get_preferences", {{"section", "proxy"}}).find("Unknown section"));
        const json guide = call_ok("get_guide", json::object());
        EXPECT_EQ("overview", guide["topic"]);
        EXPECT_NE(std::string::npos, guide["text"].get<std::string>().find("note_content"));
        EXPECT_NE(guide["topics"].end(), std::find(guide["topics"].begin(), guide["topics"].end(), json("canvases")));
        // each topic has its file, and none speaks of what Morello does not have
        for (const json& topic : guide["topics"]) {
            const std::string text = call_ok("get_guide", {{"topic", topic}})["text"].get<std::string>();
            EXPECT_GT(text.size(), 100u) << topic.get<std::string>();
            for (const char* word : {"CherryTree", "cherrytree", "codebox", "plain_text"}) EXPECT_EQ(std::string::npos, text.find(word)) << topic.get<std::string>() << " " << word;
        }
        EXPECT_NE(std::string::npos, call_err("get_guide", {{"topic", "nope"}}).find("Unknown guide topic"));
    }
}

TEST_F(AgentServerGUI, Socket)
{
    // a client in the same thread as the server
    const QString path = QString::fromStdString(CtAgentServer::socket_path(_session));
    const auto f_connect = [&path]() {
        auto uSocket = std::make_unique<QLocalSocket>();
        uSocket->connectToServer(path);
        (void)uSocket->waitForConnected(1000);
        return uSocket;
    };
    const auto f_send = [](QLocalSocket& socket, const std::string& data) {
        socket.write(data.data(), static_cast<qint64>(data.size()));
        socket.flush();
    };
    const auto f_receive = [](QLocalSocket& socket, const size_t numReplies) {
        std::vector<json> replies;
        (void)QTest::qWaitFor([&]() {
            while (socket.canReadLine()) replies.push_back(json::parse(socket.readLine().toStdString()));
            return replies.size() >= numReplies;
        }, 5000);
        return replies;
    };
    std::string error;
    ASSERT_TRUE(_server.start(error)) << error;
    // only one of them
    CtAgentServer other{[this]() { return _pWin; }, _session};
    EXPECT_FALSE(other.start(error));
    EXPECT_NE(std::string::npos, error.find("Another Morello")) << error;

    const auto uFirst = f_connect();
    ASSERT_EQ(QLocalSocket::ConnectedState, uFirst->state());
    f_send(*uFirst, R"({"jsonrpc":"2.0","method":"notifications/initialized"})" "\n"
                    R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"list_tree","arguments":{"max_depth":0}}})" "\n");
    std::vector<json> replies = f_receive(*uFirst, 1);
    ASSERT_EQ(1u, replies.size());
    EXPECT_EQ(7, replies[0]["id"]);
    EXPECT_FALSE(replies[0]["result"]["isError"].get<bool>());

    // a second client at the same time, several messages in one go, and a message in two parts
    const auto uSecond = f_connect();
    ASSERT_EQ(QLocalSocket::ConnectedState, uSecond->state());
    std::string pings;
    for (int i = 0; i < 50; ++i) pings += R"({"jsonrpc":"2.0","id":)" + std::to_string(i) + R"(,"method":"ping"})" "\n";
    f_send(*uSecond, pings);
    replies = f_receive(*uSecond, 50);
    ASSERT_EQ(50u, replies.size());
    for (int i = 0; i < 50; ++i) EXPECT_EQ(i, replies[static_cast<size_t>(i)]["id"]);
    f_send(*uFirst, R"({"jsonrpc":"2.0","id":8,)");
    QApplication::processEvents();
    f_send(*uFirst, R"("method":"ping"})" "\n");
    replies = f_receive(*uFirst, 1);
    ASSERT_EQ(1u, replies.size());
    EXPECT_EQ(8, replies[0]["id"]);

    // the first client goes away, the second stays connected
    uFirst->abort();
    QApplication::processEvents();
    f_send(*uSecond, R"({"jsonrpc":"2.0","id":9,"method":"ping"})" "\n");
    replies = f_receive(*uSecond, 1);
    ASSERT_EQ(1u, replies.size());
    EXPECT_EQ(9, replies[0]["id"]);

    _server.stop();
    EXPECT_TRUE(QTest::qWaitFor([&]() { return QLocalSocket::UnconnectedState == uSecond->state(); }, 2000));
    EXPECT_EQ(QLocalSocket::UnconnectedState, f_connect()->state());

    // it can be allowed again
    ASSERT_TRUE(_server.start(error)) << error;
    EXPECT_EQ(QLocalSocket::ConnectedState, f_connect()->state());
    _server.stop();
}

// Access is denied while the user is being asked: the reply has nowhere to go, and nothing breaks
TEST_F(AgentServerGUI, StoppedWhileTheUserIsAsked)
{
    std::string error;
    ASSERT_TRUE(_server.start(error)) << error;
    const int64_t nodeId = call_ok("add_node", {{"name", "Goes"}})["id"].get<int64_t>();
    CtAgentServer::set_confirm_hook([this](const std::string&, const std::vector<std::string>&) {
        _server.stop();
        QApplication::processEvents();
        return 0;
    });
    QLocalSocket client;
    client.connectToServer(QString::fromStdString(CtAgentServer::socket_path(_session)));
    ASSERT_TRUE(client.waitForConnected(1000));
    for (const char* tool : {"read_node", "delete_node"}) {
        client.write(QByteArray::fromStdString(ct_format(R"({{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{{"name":"{}","arguments":{{"id":{}}}}}}})", tool, nodeId)) + "\n");
    }
    EXPECT_TRUE(QTest::qWaitFor([&]() { return QLocalSocket::UnconnectedState == client.state(); }, 3000));
    EXPECT_FALSE(_server.is_running());
    EXPECT_TRUE(store().get_node_from_node_id(nodeId));
}

// Its text is not empty: nothing may be put in its place
TEST_F(AgentServerGUI, PageThatCannotBeRead)
{
    const int64_t parentId = call_ok("add_node", {{"name", "Parent"}})["id"].get<int64_t>();
    const int64_t nodeId = call_ok("add_node", {{"name", "Page"}, {"content", "the text"}, {"parent_id", parentId}})["id"].get<int64_t>();
    const CtTextBufferPtr pBuffer = store().get_node_from_node_id(nodeId).get_node_text_buffer();
    const auto f_hide = [&](const bool hidden) { store().get_node_from_node_id(nodeId).set_node_text_buffer(hidden ? CtTextBufferPtr{} : pBuffer, false/*isEdit*/); };
    f_hide(true); // it has no row in the file
    EXPECT_NE("", call_err("insert_text", {{"id", nodeId}, {"text", "more"}, {"markdown", false}}));
    EXPECT_NE("", call_err("delete_node", {{"id", parentId}}));
    ASSERT_TRUE(store().get_node_from_node_id(nodeId));
    EXPECT_TRUE(_asked.empty());
    f_hide(false);
    EXPECT_EQ("the text", node_text(nodeId));
    call_ok("insert_text", {{"id", nodeId}, {"text", " more"}, {"markdown", false}});
    bridge().undo(1);
    EXPECT_EQ("the text", node_text(nodeId));
}

// The agent asks for an edit of the page on the screen, and it is refused or changes nothing
TEST_F(AgentServerGUI, TypedAfterAnEditThatChangesNothing)
{
    const int64_t nodeId = call_ok("add_node", {{"name", "Page"}, {"content", "Dear Ann. "}, {"markdown", false}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(nodeId));
    _pWin->get_text_view().setFocus();
    QApplication::processEvents();
    const auto f_type = [&](const char* text) {
        _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
        GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), text);
        _now += 60 * 1000000; // the agent waits while the user types
    };
    const size_t numSteps = bridge().getUndoStackDescriptions().size();
    (void)call_err("replace_text", {{"id", nodeId}, {"old_text", "zzz"}, {"new_text", "y"}});
    f_type("Monday");
    bridge().undo();
    EXPECT_EQ("Dear Ann. ", _pWin->curr_buffer()->get_text().raw());
    (void)call_ok("replace_text", {{"id", nodeId}, {"old_text", "Ann"}, {"new_text", "Ann"}});
    f_type("Monday");
    bridge().undo();
    EXPECT_EQ("Dear Ann. ", _pWin->curr_buffer()->get_text().raw());
    EXPECT_EQ(numSteps, bridge().getUndoStackDescriptions().size());
}

// The line ends of Windows are other characters in the page
TEST_F(AgentServerGUI, UndoOfTextWithLineEndsOfWindows)
{
    const int64_t nodeId = call_ok("add_node", {{"name", "Page"}, {"content", "one"}, {"markdown", false}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(nodeId));
    QApplication::processEvents();
    call_ok("insert_text", {{"id", nodeId}, {"text", "\r\ntwo\r\n"}, {"markdown", false}});
    ASSERT_EQ("one\ntwo\n", _pWin->curr_buffer()->get_text().raw());
    bridge().undo();
    EXPECT_EQ("one", _pWin->curr_buffer()->get_text().raw());
    bridge().redo();
    EXPECT_EQ("one\ntwo\n", _pWin->curr_buffer()->get_text().raw());
}

// ---- Two documents. The numbers of the nodes are the same in both

class AgentDocumentsGUI : public AgentServerGUI
{
protected:
    void SetUp() override
    {
        AgentServerGUI::SetUp();
        ASSERT_TRUE(_docsTemp.isValid());
        for (const char* name : {"a.ctb", "b.ctb"}) ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, path_of(name)));
        ASSERT_TRUE(_pWin->file_open(path_of("a.ctb"), "", ""));
        _pWinA = _pWin;
        _pWinB = open_shown(path_of("b.ctb"));
        _nodeId = _pWinA->get_tree_store().get_ct_iter_first().get_node_id();
        ASSERT_EQ(_nodeId, _pWinB->get_tree_store().get_ct_iter_first().get_node_id());
    }
    std::string path_of(const std::string& name) { return fs::build_filename(_docsTemp.path().toStdString(), name); }
    static std::string text_of(CtMainWin* pWin, const int64_t nodeId)
    {
        return pWin->get_tree_store().get_node_from_node_id(nodeId).get_node_text_buffer()->get_text().raw();
    }
    // As an agent does it, over its connection
    json request(const std::string& tool, const json& args, bool& rIsError)
    {
        const json message{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", tool}, {"arguments", args}}}};
        const json result = json::parse(_server.handle_message(message.dump()))["result"];
        QApplication::processEvents();
        rIsError = result["isError"].get<bool>();
        return json::parse(result["content"][0]["text"].get<std::string>());
    }
    json ok(const std::string& tool, const json& args)
    {
        bool isError{true};
        const json result = request(tool, args, isError);
        EXPECT_FALSE(isError) << tool << ": " << result;
        return result;
    }
    std::string err(const std::string& tool, const json& args)
    {
        bool isError{false};
        const json result = request(tool, args, isError);
        EXPECT_TRUE(isError) << tool << ": " << result;
        return result.value("error", "");
    }
    json new_text(const std::string& text) { return {{"id", _nodeId}, {"content", text}, {"markdown", false}}; }

    const QTemporaryDir _docsTemp;
    CtMainWin* _pWinA{nullptr};
    CtMainWin* _pWinB{nullptr}; // _pWin is the active one
    int64_t    _nodeId{0};
};

// The user clicks into the window of another document while the agent works
TEST_F(AgentDocumentsGUI, TheWindowOfTheUserIsAnotherOne)
{
    const std::string before = text_of(_pWinB, _nodeId);
    EXPECT_EQ(path_of("a.ctb"), ok("read_node", {{"id", _nodeId}}).value("document", ""));
    _pWin = _pWinB;
    EXPECT_EQ(path_of("a.ctb"), ok("set_node_content", new_text("of a")).value("document", ""));
    ok("insert_text", {{"id", _nodeId}, {"text", "!"}, {"markdown", false}});
    ok("update_node", {{"id", _nodeId}, {"name", "Name of a"}});
    EXPECT_EQ(before, text_of(_pWinB, _nodeId));
    EXPECT_FALSE(_pWinB->get_file_save_needed());
    EXPECT_EQ("of a!", text_of(_pWinA, _nodeId));
    EXPECT_EQ("Name of a", _pWinA->get_tree_store().get_node_from_node_id(_nodeId).get_node_name());

    // the agent learns where the user is, and goes there only when it says so
    json current = ok("get_current_node", json::object());
    EXPECT_EQ(path_of("a.ctb"), current.value("document", ""));
    EXPECT_EQ(path_of("b.ctb"), current.value("user_document", ""));
    ok("set_node_content", new_text("still of a"));
    EXPECT_EQ("still of a", text_of(_pWinA, _nodeId));
    current = ok("get_current_node", {{"switch_document", true}});
    EXPECT_EQ(path_of("b.ctb"), current.value("document", ""));
    EXPECT_FALSE(current.contains("user_document"));
    // what it has read was the node of the other document
    _pWinB->get_tree_view().set_cursor_safe(_pWinB->get_tree_store().get_node_from_node_id(_nodeId).first_child());
    ok("get_current_node", {{"switch_document", true}});
    EXPECT_EQ(before, text_of(_pWinB, _nodeId));
}

TEST_F(AgentDocumentsGUI, AfterAChangeOfTheDocumentTheNodesAreReadAgain)
{
    const std::string before = text_of(_pWinB, _nodeId);
    const int64_t otherId = _pWinB->get_tree_store().get_ct_iter_first().first_child() ? _pWinB->get_tree_store().get_ct_iter_first().first_child().get_node_id()
                                                                                       : (++_pWinB->get_tree_store().get_ct_iter_first()).get_node_id();
    _pWinB->get_tree_view().set_cursor_safe(_pWinB->get_tree_store().get_node_from_node_id(otherId));
    ok("read_node", {{"id", _nodeId}});
    _pWin = _pWinB;
    ok("get_current_node", {{"switch_document", true}});
    for (const auto& [tool, args] : std::vector<std::pair<std::string, json>>{
            {"set_node_content", new_text("of a")}, {"insert_text", {{"id", _nodeId}, {"text", "x"}}}, {"delete_node", {{"id", _nodeId}}},
            {"update_node", {{"id", _nodeId}, {"name", "x"}}}, {"move_node", {{"id", _nodeId}, {"new_parent_id", 0}}},
            {"add_node", {{"name", "x"}, {"parent_id", _nodeId}}}, {"add_canvas", {{"id", _nodeId}, {"x", 1}, {"y", 1}, {"width", 50}, {"height", 50}}}}) {
        EXPECT_NE(std::string::npos, err(tool, args).find("b.ctb")) << tool;
    }
    EXPECT_EQ(before, text_of(_pWinB, _nodeId));
    EXPECT_FALSE(_pWinB->get_file_save_needed());
    EXPECT_TRUE(_asked.empty());
    ok("read_node", {{"id", _nodeId}});
    ok("set_node_content", new_text("of b"));
    EXPECT_EQ("of b", text_of(_pWinB, _nodeId));
}

// A new connection knows nothing: the agent may have the number from another day
TEST_F(AgentDocumentsGUI, TheFirstRequestIsAChange)
{
    const std::string before = text_of(_pWinA, _nodeId);
    EXPECT_NE(std::string::npos, err("set_node_content", new_text("of another day")).find("read_node"));
    EXPECT_EQ(before, text_of(_pWinA, _nodeId));
    ok("list_tree", {{"max_depth", 0}});
    ok("set_node_content", new_text("of a"));
    const int64_t newId = ok("add_node", {{"name", "New"}})["id"].get<int64_t>();
    ok("insert_text", {{"id", newId}, {"text", "text"}});
}

TEST_F(AgentDocumentsGUI, TheDocumentIsClosed)
{
    const std::string before = text_of(_pWinB, _nodeId);
    ok("read_node", {{"id", _nodeId}});
    close_window(_pWinA);
    _pWin = _pWinB;
    for (const char* tool : {"set_node_content", "read_node"}) {
        const std::string error = err(tool, new_text("of a"));
        EXPECT_NE(std::string::npos, error.find("a.ctb")) << error;
        EXPECT_NE(std::string::npos, error.find("b.ctb")) << error;
    }
    EXPECT_EQ(before, text_of(_pWinB, _nodeId));
    EXPECT_EQ(path_of("b.ctb"), ok("get_current_node", json::object()).value("document", ""));
    ok("read_node", {{"id", _nodeId}});
    ok("set_node_content", new_text("of b"));
    EXPECT_EQ("of b", text_of(_pWinB, _nodeId));
}

TEST_F(AgentDocumentsGUI, AnotherDocumentInTheSameWindow)
{
    close_window(_pWinB);
    ok("read_node", {{"id", _nodeId}});
    ASSERT_TRUE(_pWinA->file_open(path_of("b.ctb"), "", ""));
    const std::string before = text_of(_pWinA, _nodeId);
    EXPECT_NE(std::string::npos, err("set_node_content", new_text("of a")).find("b.ctb"));
    EXPECT_EQ(before, text_of(_pWinA, _nodeId));
    EXPECT_FALSE(_pWinA->get_file_save_needed());

    // documents without a file have no path that tells them apart
    ok("get_current_node", json::object());
    _pWinA->reset();
    const int64_t firstId = ok("get_current_node", json::object()).contains("document") ? ok("add_node", {{"name", "First"}})["id"].get<int64_t>() : 0;
    _pWinA->reset();
    call_ok("add_node", {{"name", "Second"}, {"content", "second"}, {"markdown", false}});
    ASSERT_TRUE(_pWinA->get_tree_store().get_node_from_node_id(firstId));
    (void)err("insert_text", {{"id", firstId}, {"text", "x"}});
    EXPECT_EQ("second", text_of(_pWinA, firstId));
}

// The same document again is no other document
TEST_F(AgentDocumentsGUI, TheSameDocumentIsLoadedAgain)
{
    ok("read_node", {{"id", _nodeId}});
    ASSERT_TRUE(_pWinA->file_open(path_of("a.ctb"), "", "", true/*is_reload*/));
    ok("set_node_content", new_text("one"));
    ASSERT_TRUE(_pWinA->file_save_as(path_of("c.ctb")));
    EXPECT_EQ(path_of("c.ctb"), ok("set_node_content", new_text("two")).value("document", ""));
    ASSERT_TRUE(_pWinA->file_save(false/*need_vacuum*/));
    ASSERT_TRUE(_pWinA->file_open(path_of("c.ctb"), "", ""));
    ok("set_node_content", new_text("three"));
    ASSERT_TRUE(_pWinA->file_save(false/*need_vacuum*/));
    // in another window
    close_window(_pWinA);
    _pWin = open_shown(path_of("c.ctb"));
    ok("set_node_content", new_text("four"));
    EXPECT_EQ("four", text_of(_pWin, _nodeId));
}

// Each agent has its own document
TEST_F(AgentDocumentsGUI, TwoAgents)
{
    std::string error;
    ASSERT_TRUE(_server.start(error)) << error;
    QLocalSocket first, second;
    const auto f_call = [&](QLocalSocket& socket, const std::string& tool, const json& args) {
        if (QLocalSocket::ConnectedState != socket.state()) {
            socket.connectToServer(QString::fromStdString(CtAgentServer::socket_path(_session)));
            EXPECT_TRUE(socket.waitForConnected(1000));
        }
        const json message{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", tool}, {"arguments", args}}}};
        socket.write(QByteArray::fromStdString(message.dump() + "\n"));
        EXPECT_TRUE(QTest::qWaitFor([&]() { return socket.canReadLine(); }, 5000));
        const json result = json::parse(socket.readLine().toStdString())["result"];
        EXPECT_FALSE(result["isError"].get<bool>()) << result;
        return json::parse(result["content"][0]["text"].get<std::string>());
    };
    f_call(first, "read_node", {{"id", _nodeId}});
    _pWin = _pWinB;
    f_call(second, "read_node", {{"id", _nodeId}});
    f_call(first, "set_node_content", new_text("first"));
    f_call(second, "set_node_content", new_text("second"));
    EXPECT_EQ("first", text_of(_pWinA, _nodeId));
    EXPECT_EQ("second", text_of(_pWinB, _nodeId));
    _server.stop();
}

// Work in another document does not start the count of the removed text again
TEST_F(AgentDocumentsGUI, RemovedTextIsCountedForEachDocument)
{
    for (CtMainWin* pWin : {_pWinA, _pWinB}) {
        _pWin = pWin;
        call_ok("set_node_content", new_text(std::string(3000, 'x')));
    }
    CtAgentServer::reset_session();
    _asked.clear();
    _pWin = _pWinA;
    call_ok("replace_text", {{"id", _nodeId}, {"old_text", std::string(1900, 'x')}, {"new_text", ""}, {"replace_all", true}});
    _pWin = _pWinB;
    call_ok("replace_text", {{"id", _nodeId}, {"old_text", std::string(1900, 'x')}, {"new_text", ""}, {"replace_all", true}});
    EXPECT_TRUE(_asked.empty());
    _pWin = _pWinA;
    call_ok("replace_text", {{"id", _nodeId}, {"old_text", std::string(900, 'x')}, {"new_text", ""}, {"replace_all", true}});
    EXPECT_EQ(1u, _asked.size());
}

// ---- The XML of an agent

TEST_F(AgentServerGUI, WrongXmlIsRefused)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}, {"content", "the text"}, {"markdown", false}})["id"].get<int64_t>();
    const size_t numSteps = bridge().getUndoStackDescriptions().size();
    const auto f_table = [](const std::string& attributes, const std::string& rows) { return "<table " + attributes + ">" + rows + "</table>"; };
    const std::string row{"<row><cell><rich_text>cell</rich_text></cell></row>"};
    const std::string png = "iVBORw0KGgo=";
    // the XML, and what the error has to name
    const std::vector<std::pair<std::string, std::string>> cases{
        {"<node><rich_text>new</rich_text></node>", "node"},
        {"<root><rich_text>new</rich_text></root>", "root"},
        {"outside<rich_text>new</rich_text>", "outside"},
        {"<rich_text>new</rich_text> <rich_text>text</rich_text>", "rich_text"},
        {"<p>new</p>", "p"},
        {"<rich_text>one <b>two</b> three</rich_text>", "b"},
        {"<rich_text bold=\"true\">new</rich_text>", "bold"},
        {"<rich_text foreground=\"reddish\">new</rich_text>", "reddish"},
        {"<rich_text scale=\"h9\">new</rich_text>", "h9"},
        {"<rich_text weight=\"bold\">new</rich_text>", "weight"},
        {"<rich_text indent=\"much\">new</rich_text>", "much"},
        {"<rich_text link=\"https://example.com\">new</rich_text>", "link"},
        {"<rich_text link=\"node abc\">new</rich_text>", "link"},
        {"<rich_text link=\"webs\">new</rich_text>", "link"},
        {f_table("col_max=\"60\"", row), "is_rich"},
        {f_table("is_rich=\"1\" col_max=\"auto\"", row), "auto"},
        {f_table("is_rich=\"1\" col_max=\"\"", row), "col_max"},
        {f_table("is_rich=\"1\" col_max=\"99999999999\"", row), "99999999999"},
        {f_table("is_rich=\"1\" col_widths=\"60,wide\"", row), "wide"},
        {f_table("is_rich=\"1\" ts_creation=\"\"", row), "ts_creation"},
        {f_table("is_rich=\"1\" ts_lastsave=\"yesterday\"", row), "yesterday"},
        {f_table("is_rich=\"1\" border_width=\"thin\"", row), "thin"},
        {f_table("is_rich=\"1\" cell_bg_colors=\"red\"", row), "cell_bg_colors"},
        {f_table("is_rich=\"1\" colour=\"red\"", row), "colour"},
        {f_table("is_rich=\"1\"", ""), "table"},
        {f_table("is_rich=\"1\"", "<row></row>"), "row"},
        {f_table("is_rich=\"1\"", "text" + row), "text"},
        {f_table("is_rich=\"1\"", "<tr><td>x</td></tr>"), "tr"},
        {f_table("is_rich=\"1\"", "<row><cell>x<rich_text>y</rich_text></cell></row>"), "cell"},
        {f_table("is_rich=\"1\"", "<row><cell><rich_text>a<i>b</i></rich_text></cell></row>"), "i"},
        {f_table("is_rich=\"1\"", "<row><cell>" + f_table("is_rich=\"1\"", row) + "</cell></row>"), "table"},
        {f_table("is_rich=\"1\"", "<row><cell><encoded_png anchor=\"a\" ts_creation=\"x\"/></cell></row>"), "ts_creation"},
        {"<encoded_png link=\"\"/>", "encoded_png"},
        {"<encoded_png>not base64!</encoded_png>", "encoded_png"},
        {"<encoded_png>" + png + "<b/></encoded_png>", "b"},
        {"<encoded_png display_width=\"wide\">" + png + "</encoded_png>", "wide"},
        {"<encoded_png filename=\"a.txt\" time=\"now\">YQ==</encoded_png>", "now"},
        {"<encoded_png anchor=\"a\" justification=\"top\"/>", "top"},
        {"<encoded_png anchor=\"a\" keep=\"first\"/>", "first"},
    };
    for (const auto& [xml, name] : cases) {
        const std::string error = call_err("set_node_content", {{"id", id}, {"format", "xml"}, {"content", xml}});
        EXPECT_NE(std::string::npos, error.find(name)) << xml << "\n" << error;
        EXPECT_EQ("the text", node_text(id)) << xml;
        ASSERT_EQ(numSteps, bridge().getUndoStackDescriptions().size()) << xml;
    }
    EXPECT_TRUE(_asked.empty());
}

// What is accepted can be saved, and is the same when the document is opened again
TEST_F(AgentServerGUI, AcceptedXmlCanBeSaved)
{
    const QTemporaryDir temp;
    const std::string path = fs::build_filename(temp.path().toStdString(), "saved.ctb");
    const std::string row{"<row><cell><rich_text>cell</rich_text></cell><cell>plain</cell></row>"};
    std::vector<int64_t> ids;
    for (const std::string& xml : std::vector<std::string>{
            "",
            "<rich_text/>",
            "\n  <rich_text weight=\"heavy\" foreground=\"#c00\" indent=\"2\">new</rich_text>\n  <rich_text link=\"webs https://a.b\">text</rich_text>\n",
            "<rich_text><![CDATA[a < b]]> &amp; <!-- a comment --> c</rich_text>",
            "<table is_rich=\"1\" cell_bg_colors=\"0,0:#ff0000;1,1:#00ff00\" col_widths=\"10,20\">" + row + row + "</table>",
            "<table is_rich=\"1\" col_min=\"60\" col_max=\"60\" col_widths=\"\"><row><cell><encoded_png anchor=\"in\"/></cell></row></table>",
            "<table><row><cell>an old</cell><cell>table</cell></row></table>",
            "<codebox frame_width=\"500\" frame_height=\"100\" width_in_pixels=\"1\" syntax_highlighting=\"sh\">ls</codebox>",
            "<encoded_png filename=\"a.txt\" time=\"5\">YQ==</encoded_png><encoded_png filename=\"__ct_special.tex\">x^2</encoded_png>"}) {
        const int64_t id = call_ok("add_node", {{"name", "Page"}, {"content", "old"}})["id"].get<int64_t>();
        call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", xml}});
        ids.push_back(id);
    }
    EXPECT_EQ("a < b &  c", node_text(ids[3]));
    // a table gets its default values in the file
    const auto f_read = [&]() {
        std::vector<std::string> pages;
        for (const int64_t id : ids) pages.push_back(call_ok("read_node", {{"id", id}}).dump());
        return pages;
    };
    const std::vector<std::string> before = f_read();
    ASSERT_TRUE(_pWin->file_save_as(path));
    EXPECT_EQ(before, f_read());
    EXPECT_EQ(2u, objects_of(store().get_node_from_node_id(ids[8])).size());
}

// The XML of each page of a document is right when it comes back
TEST_F(AgentServerGUI, TheXmlOfAPageIsAccepted)
{
    _config().agentConfirmDeletions = true;
    const json tree = call_ok("list_tree", json::object());
    for (const json& node : tree["nodes"]) {
        const int64_t id = node["id"].get<int64_t>();
        if (store().get_node_from_node_id(id).get_node_read_only()) continue;
        const std::string xml = unwrap_note(call_ok("read_node", {{"id", id}, {"format", "xml"}})["xml"].get<std::string>());
        const CtNodeContent before = buildContentFromBuffer(store().get_node_from_node_id(id).get_node_text_buffer());
        call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", xml}});
        EXPECT_EQ(before.toXml().raw(), buildContentFromBuffer(store().get_node_from_node_id(id).get_node_text_buffer()).toXml().raw()) << node["name"];
    }
    EXPECT_TRUE(_asked.empty()) << _asked.front();
}

// The page of the user stays open, and what he types next in it is a step
TEST_F(AgentServerGUI, TypedAfterTheDeletionOfAnotherNode)
{
    const int64_t pageId = call_ok("add_node", {{"name", "Page"}, {"content", "text"}})["id"].get<int64_t>();
    const int64_t nextId = call_ok("add_node", {{"name", "Next"}, {"content", "next"}})["id"].get<int64_t>();
    for (const bool inCell : {false, true}) {
        SCOPED_TRACE(inCell ? "in a cell" : "in the page");
        const int64_t otherId = call_ok("add_node", {{"name", "Other"}, {"content", "other"}})["id"].get<int64_t>();
        _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(pageId));
        _pWin->get_text_view().setFocus();
        if (inCell) {
            CtTableRich* const pTable = insert_rich_table(_pWin, {{CtCellContent{}, CtCellContent{}}}, 100, 0);
            _pWin->text_undo_point(_pWin->get_text_view());
            pTable->set_current_row_column(0, 1);
            pTable->grab_focus();
            QApplication::processEvents();
            ASSERT_TRUE(_pWin->active_text_view().is_table_cell());
        }
        call_ok("delete_node", {{"id", otherId}});
        ASSERT_FALSE(store().get_node_from_node_id(otherId));
        ASSERT_EQ(pageId, _pWin->curr_tree_iter().get_node_id());
        const size_t steps = bridge().getUndoStackDescriptions().size();
        const std::string before = UT::in_short(buildContentFromBuffer(_pWin->curr_buffer()));
        GuiEventSimulator::simulate_text_typed(&_pWin->active_text_view(), "typed");
        const std::string after = UT::in_short(buildContentFromBuffer(_pWin->curr_buffer()));
        ASSERT_NE(before, after);
        _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(nextId));
        QApplication::processEvents();
        EXPECT_EQ(steps + 1u, bridge().getUndoStackDescriptions().size());
        ASSERT_TRUE(bridge().undo());
        QApplication::processEvents();
        EXPECT_EQ(before, UT::in_short(buildContentFromBuffer(store().get_node_from_node_id(pageId).get_node_text_buffer())));
        ASSERT_TRUE(bridge().redo());
        EXPECT_EQ(after, UT::in_short(buildContentFromBuffer(store().get_node_from_node_id(pageId).get_node_text_buffer())));
    }
}

// The characters of markup in formulas and cells
TEST_F(AgentServerGUI, MarkupInFormulasAndCells)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(id));
    CtWidgetDesc table = CtTableOps::make_table(2, 2, 60);
    table.richTableData[1][0].textSpans = {CtTextSpan{CtString{"a < b &lt; c"}}};
    CtWidgetDesc formula = CtImageLatex::make_desc("$a < b & c$");
    (void)insertObject(_pWin->curr_buffer(), _pWin->curr_buffer()->end(), formula);
    formula.setProperty("char_offset", "3");
    table.richTableData[1][0].embeddedWidgets = {formula};
    (void)insertObject(_pWin->curr_buffer(), _pWin->curr_buffer()->end(), table);
    QApplication::processEvents();
    const std::string before = buildContentFromBuffer(_pWin->curr_buffer()).toXml().raw();
    const std::string xml = unwrap_note(call_ok("read_node", {{"id", id}, {"format", "xml"}})["xml"].get<std::string>());
    CtXmlDocument doc;
    EXPECT_NO_THROW(doc.parse("<node>" + xml + "</node>"));
    call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", xml}});
    EXPECT_EQ(before, buildContentFromBuffer(_pWin->curr_buffer()).toXml().raw());
    const std::vector<PlacedObject> objects = objects_of(store().get_node_from_node_id(id));
    ASSERT_EQ(2u, objects.size());
    EXPECT_EQ("$a < b & c$", objects[0].desc.getContent());
    const CtCellContent& cell = objects[1].desc.richTableData.at(1).at(0);
    EXPECT_EQ("a < b &lt; c", cell.getPlainText());
    ASSERT_EQ(1u, cell.embeddedWidgets.size());
    EXPECT_EQ("$a < b & c$", cell.embeddedWidgets[0].getContent());
}

// Of an older version, or of another program
TEST_F(AgentServerGUI, WrongNumbersInAnObjectDoNotStopTheSave)
{
    const QTemporaryDir temp;
    const int64_t id = call_ok("add_node", {{"name", "Page"}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(id));
    for (const char* value : {"auto", "", "99999999999999999999"}) {
        CtWidgetDesc table = CtTableOps::make_table(2, 2, 60);
        for (const char* name : {"col_min", "col_max", "ts_creation", "ts_lastsave"}) table.setProperty(name, value);
        CtWidgetDesc file{CtAnchWidgType::ImageEmbFile, {{"filename", "a.txt"}, {"time", value}, {"ts_creation", value}}};
        file.contentData = "YQ==";
        for (const CtWidgetDesc& desc : {table, file}) (void)insertObject(_pWin->curr_buffer(), _pWin->curr_buffer()->end(), desc);
    }
    QApplication::processEvents();
    _pWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
    ASSERT_TRUE(_pWin->file_save_as(fs::build_filename(temp.path().toStdString(), "saved.ctb")));
    EXPECT_EQ(6u, objects_of(store().get_node_from_node_id(id)).size());
}

// A link that no function can follow
TEST_F(AgentServerGUI, WrongLinks)
{
    for (const char* link : {"", "node", "node abc", "node 99999999999999999999", "webs", "file", "fold"}) {
        EXPECT_NO_THROW((void)CtMiscUtil::get_link_entry_from_property(link)) << link;
    }
    EXPECT_EQ(12, CtMiscUtil::get_link_entry_from_property("node 12 a b").node_id);
    EXPECT_EQ("a b", CtMiscUtil::get_link_entry_from_property("node 12 a b").anch);
}

// ---- The question before something goes

TEST_F(AgentServerGUI, QuestionForWhatIsInTheTables)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}})["id"].get<int64_t>();
    const auto f_image = [](const int width) {
        QImage image{width, 3, QImage::Format_RGB32};
        image.fill(Qt::red);
        return CtBase64::encode(CtPixbuf{image}.to_png());
    };
    const auto f_png = [&](const int width) { return "<encoded_png link=\"\">" + f_image(width) + "</encoded_png>"; };
    const std::string file{"<encoded_png filename=\"plan.txt\" time=\"5\">YQ==</encoded_png>"};
    const auto f_cell = [](const std::string& in) { return "<cell>" + in + "</cell>"; };
    const auto f_text = [](const std::string& text) { return "<rich_text>" + text + "</rich_text>"; };
    const auto f_table = [](const std::vector<std::string>& rows) {
        std::string ret{"<table is_rich=\"1\" col_min=\"60\" col_max=\"60\" col_widths=\"\">"};
        for (const std::string& row : rows) ret += "<row>" + row + "</row>";
        return ret + "</table>";
    };
    // True when the user was asked. The answer is no, and then nothing may have changed
    const auto f_asks = [&](const std::string& from, const std::string& tool, json args) {
        _config().agentConfirmDeletions = false;
        call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", from}});
        _config().agentConfirmDeletions = true;
        CtAgentServer::reset_session();
        _asked.clear();
        _answer = 0;
        args["id"] = id;
        const std::string before = call_ok("read_node", {{"id", id}, {"format", "xml"}})["xml"].get<std::string>();
        bool isError{false};
        (void)CtAgentServer::call_tool(_pWin, tool, args.dump(), isError);
        _answer = 1;
        EXPECT_EQ(isError, not _asked.empty()) << tool;
        if (isError) { EXPECT_EQ(before, call_ok("read_node", {{"id", id}, {"format", "xml"}})["xml"].get<std::string>()); }
        return isError;
    };
    const auto f_xml = [](const std::string& to) { return json{{"format", "xml"}, {"content", to}}; };
    const std::string two = f_cell(f_text("a")) + f_cell(f_text("b"));
    const std::string table = f_table({two, two, two});
    const std::string set{"set_node_content"};

    // the table stays, or its text is another one
    EXPECT_FALSE(f_asks(table, set, f_xml(f_text("new") + table)));
    EXPECT_FALSE(f_asks(table, set, f_xml(f_table({two, f_cell(f_text("a")) + f_cell(f_text("c")), two}))));
    EXPECT_FALSE(f_asks(table, set, f_xml(f_table({two, two, two, two}))));
    // rows, columns and a whole table
    EXPECT_TRUE(f_asks(table, set, f_xml(f_table({two, two}))));
    EXPECT_TRUE(f_asks(table, set, f_xml(f_table({f_cell(f_text("a")), f_cell(f_text("a")), f_cell(f_text("a"))}))));
    EXPECT_TRUE(f_asks(table, set, {{"content", "| x |\n| --- |\n"}}));
    EXPECT_TRUE(f_asks(table + f_text("x") + f_table({two}), set, f_xml(f_table({two}) + f_text("x") + f_table({two}))));
    // a lot of text in the cells
    const std::string big = f_table({f_cell(f_text(std::string(1500, 'a'))) + f_cell(f_text(std::string(1500, 'b')))});
    EXPECT_TRUE(f_asks(big, set, f_xml(f_table({f_cell(f_text("a")) + f_cell(f_text("b"))}))));
    EXPECT_NE(std::string::npos, _asked.front().find("2998 characters")) << _asked.front();
    // pictures and files in the cells
    const auto f_with = [&](const std::string& object) { return f_table({f_cell(f_text("a") + object) + f_cell(f_text("b"))}); };
    for (const std::string& object : {f_png(4), file}) {
        EXPECT_FALSE(f_asks(f_with(object), set, f_xml(f_text("x") + f_with(object))));
        EXPECT_FALSE(f_asks(f_with(object), set, f_xml(object + f_table({two})))); // it has moved
        EXPECT_TRUE(f_asks(f_with(object), set, f_xml(f_table({two}))));
        EXPECT_TRUE(f_asks(f_with(object), set, {{"content", "| a | b |\n| --- | --- |\n"}}));
    }
    EXPECT_NE(std::string::npos, _asked.front().find("plan.txt")) << _asked.front();
    // another picture in the place of the old one
    EXPECT_TRUE(f_asks(f_png(4), set, f_xml(f_png(5))));
    EXPECT_TRUE(f_asks(f_with(f_png(4)), set, f_xml(f_with(f_png(5)))));
    EXPECT_FALSE(f_asks(f_png(4), set, f_xml("<encoded_png keep=\"0\" link=\"\" display_width=\"8\" display_height=\"6\"/>")));
    EXPECT_FALSE(f_asks(f_png(4) + f_png(5), set, f_xml("<encoded_png keep=\"1\"/><encoded_png keep=\"0\"/>")));
    EXPECT_TRUE(f_asks(f_png(4) + f_png(5), set, f_xml("<encoded_png keep=\"1\"/>")));
    const std::string path = fs::build_filename(_backupTemp.path().toStdString(), "..", ct_format("f9_{}.png", QCoreApplication::applicationPid()));
    fs::file_set_contents(path, CtBase64::decode(f_image(6)));
    // the file is outside of the home folder, which is a question too
    (void)f_asks(f_png(4), "update_object", {{"object_index", 0}, {"expect_kind", "image"}, {"properties", {{"path", path}}}});
    _config().agentConfirmDeletions = true;
    std::string all;
    call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", f_png(4)}});
    _asked.clear();
    call_ok("update_object", {{"id", id}, {"object_index", 0}, {"expect_kind", "image"}, {"properties", {{"path", path}}}});
    for (const std::string& question : _asked) all += question + "\n";
    EXPECT_NE(std::string::npos, all.find("image, 4x3")) << all;
    fs::remove(path);
    // the text of a formula counts as text
    const auto f_latex = [](const std::string& source) { return "<encoded_png filename=\"__ct_special.tex\">" + source + "</encoded_png>"; };
    EXPECT_FALSE(f_asks(f_latex("x^2"), set, f_xml(f_latex("x^3"))));
    EXPECT_TRUE(f_asks(f_latex(std::string(2500, 'x')), set, f_xml(f_latex("y"))));
    EXPECT_TRUE(f_asks(f_latex(std::string(2500, 'x')), "update_object", {{"object_index", 0}, {"expect_kind", "latex"}, {"content", "y"}}));
    EXPECT_TRUE(f_asks(f_latex("x"), set, f_xml(f_text("y"))));
    // the place of an object is a character of the text
    const std::string placeholder{"\xEF\xBF\xBC"};
    call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", f_text("a") + f_png(4)}});
    EXPECT_NE("", call_err("replace_text", {{"id", id}, {"old_text", "a" + placeholder}, {"new_text", ""}}));
    EXPECT_EQ(1u, objects_of(store().get_node_from_node_id(id)).size());

    // what a deletion would take is told with what is in the cells
    call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content", big + f_with(file)}});
    _asked.clear();
    call_ok("delete_object", {{"id", id}, {"object_index", 1}, {"expect_kind", "table"}});
    EXPECT_NE(std::string::npos, _asked.back().find("plan.txt")) << _asked.back();
    _answer = 0;
    (void)call_err("delete_node", {{"id", id}});
    EXPECT_NE(std::string::npos, _asked.back().find("3000 characters")) << _asked.back();
    _answer = 1;
}

// The agent can only see an object in a cell when it is told
TEST_F(AgentServerGUI, ObjectsInCellsAreShown)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}})["id"].get<int64_t>();
    call_ok("set_node_content", {{"id", id}, {"format", "xml"}, {"content",
        "<table is_rich=\"1\"><row><cell><rich_text>be</rich_text><encoded_png filename=\"plan.txt\" time=\"5\">YQ==</encoded_png><rich_text>fore</rich_text></cell><cell/></row></table>"}});
    const json node = call_ok("read_node", {{"id", id}});
    EXPECT_NE(std::string::npos, node["text"].get<std::string>().find("be⟦file plan.txt⟧fore | ")) << node["text"];
    const json inCells = node["objects"][0]["objects_in_cells"];
    ASSERT_EQ(1u, inCells.size());
    EXPECT_EQ("file", inCells[0]["kind"]);
    EXPECT_EQ(0, inCells[0]["row"]);
    EXPECT_EQ(0, inCells[0]["col"]);
}

TEST_F(AgentServerGUI, QuestionForADrawingThatIsReplaced)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}})["id"].get<int64_t>();
    call_ok("add_canvas", {{"id", id}, {"x", 10}, {"y", 10}, {"width", 300}, {"height", 150}});
    json points = json::array();
    for (int i = 0; i < 100; ++i) points.push_back(json::array({i, 50 + i % 7}));
    const auto f_edit = [&](const json& op) { return json{{"id", id}, {"canvas_index", 0}, {"operations", json::array({op})}}; };
    call_ok("edit_canvas", f_edit({{"op", "add"}, {"type", "freehand"}, {"points", points}}));
    call_ok("edit_canvas", f_edit({{"op", "add"}, {"type", "text"}, {"x", 1}, {"y", 1}, {"text", std::string(2500, 't')}}));
    call_ok("edit_canvas", f_edit({{"op", "add"}, {"type", "rectangle"}, {"x", 1}, {"y", 1}, {"width", 9}, {"height", 9}}));
    _asked.clear();
    call_ok("edit_canvas", f_edit({{"op", "update"}, {"index", 0}, {"color", "#ff0000"}}));
    call_ok("edit_canvas", f_edit({{"op", "update"}, {"index", 2}, {"x", 2}, {"y", 2}, {"width", 20}, {"height", 9}}));
    EXPECT_TRUE(_asked.empty());
    _answer = 0;
    (void)call_err("edit_canvas", f_edit({{"op", "update"}, {"index", 0}, {"points", {{1, 1}, {2, 2}}}}));
    (void)call_err("edit_canvas", f_edit({{"op", "update"}, {"index", 0}, {"type", "line"}, {"from", {1, 1}}, {"to", {2, 2}}}));
    (void)call_err("edit_canvas", f_edit({{"op", "update"}, {"index", 1}, {"text", "t"}}));
    EXPECT_EQ(3u, _asked.size());
    const auto strokes = bridge().getDocumentModel()->getNodeById(id)->getDrawingCanvases().at(0).strokes;
    EXPECT_EQ(100u, strokes.at(0).points.size());
    EXPECT_EQ(2500u, strokes.at(1).textContent.size());
    _answer = 1;
}

// ---- The user works in the same window

// A window of Morello, a menu or a stroke is open: the page has to stay as it is until the end
TEST_F(AgentServerGUI, NoChangeWhileTheUserIsInTheMiddleOfSomething)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}, {"content", "the text"}, {"markdown", false}})["id"].get<int64_t>();
    const int64_t otherId = call_ok("add_node", {{"name", "Other"}})["id"].get<int64_t>();
    call_ok("insert_object", {{"id", id}, {"kind", "table"}, {"properties", {{"rows", json::array({json::array({"A"})})}}}});
    call_ok("add_canvas", {{"id", id}, {"x", 50}, {"y", 50}, {"width", 300}, {"height", 200}});
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(id));
    QApplication::processEvents();
    const json stroke{{"op", "add"}, {"type", "rectangle"}, {"x", 1}, {"y", 1}, {"width", 9}, {"height", 9}};
    const std::vector<std::pair<std::string, json>> changes{
        {"select_node", {{"id", otherId}}},
        {"add_node", {{"name", "New"}}},
        {"move_node", {{"id", otherId}, {"new_parent_id", id}}},
        {"delete_node", {{"id", otherId}}},
        {"update_node", {{"id", id}, {"name", "x"}}},
        {"replace_text", {{"id", id}, {"old_text", "text"}, {"new_text", "x"}}},
        {"insert_text", {{"id", id}, {"text", "x"}}},
        {"set_node_content", {{"id", id}, {"content", "x"}}},
        {"format_text", {{"id", id}, {"text", "text"}, {"set", {{"bold", true}}}}},
        {"insert_object", {{"id", id}, {"kind", "anchor"}, {"properties", {{"name", "x"}}}}},
        {"edit_table", {{"id", id}, {"object_index", 0}, {"expect_kind", "table"}, {"operations", {{{"op", "set_cell"}, {"row", 0}, {"col", 0}, {"text", "x"}}}}}},
        {"delete_object", {{"id", id}, {"object_index", 0}, {"expect_kind", "table"}}},
        {"add_canvas", {{"id", id}, {"x", 1}, {"y", 1}, {"width", 50}, {"height", 50}}},
        {"update_canvas", {{"id", id}, {"canvas_index", 0}, {"name", "x"}}},
        {"edit_canvas", {{"id", id}, {"canvas_index", 0}, {"operations", json::array({stroke})}}},
        {"delete_canvas", {{"id", id}, {"canvas_index", 0}}}};
    _asked.clear();
    const auto f_all_wait = [&](const char* what) {
        const size_t numSteps = bridge().getUndoStackDescriptions().size();
        for (const auto& [tool, args] : changes) EXPECT_NE(std::string::npos, call_err(tool, args).find("try again")) << what << ": " << tool;
        EXPECT_EQ(numSteps, bridge().getUndoStackDescriptions().size()) << what;
        EXPECT_EQ(id, _pWin->curr_tree_iter().get_node_id()) << what;
        EXPECT_TRUE(_asked.empty()) << what;
        // reading does not wait
        EXPECT_NE(std::string::npos, node_text(id).find("the text")) << what;
        call_ok("list_tree", json::object());
        call_ok("get_current_node", json::object());
        call_ok("search", {{"query", "text"}});
        call_ok("render_canvas", {{"id", id}, {"canvas_index", 0}});
    };
    {
        QDialog dialog{_pWin};
        dialog.setModal(true);
        dialog.show();
        f_all_wait("window");
    }
    {
        QMenu menu{_pWin};
        menu.addAction("one");
        menu.popup(QPoint{10, 10});
        f_all_wait("menu");
    }
    // a stroke with the pencil
    CtDrawingOverlay* const pOverlay = _pWin->get_drawing_overlay();
    pOverlay->setDrawingMode(true);
    ASSERT_TRUE(pOverlay->isDrawingMode());
    const auto f_mouse = [&](const QEvent::Type type, const QPoint& at) {
        QMouseEvent event{type, QPointF{at}, QPointF{pOverlay->mapToGlobal(at)}, QEvent::MouseMove == type ? Qt::NoButton : Qt::LeftButton,
                          QEvent::MouseButtonRelease == type ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(pOverlay, &event);
    };
    const auto f_strokes = [&]() { return bridge().getDocumentModel()->getNodeById(id)->getDrawingCanvases().at(0).strokes; };
    f_mouse(QEvent::MouseButtonPress, {200, 150});
    f_mouse(QEvent::MouseButtonRelease, {200, 150});
    pOverlay->setCurrentTool(CtDrawingTool::Pencil);
    const size_t numBefore = f_strokes().size();
    f_mouse(QEvent::MouseButtonPress, {100, 100});
    f_mouse(QEvent::MouseMove, {150, 120});
    ASSERT_TRUE(pOverlay->is_in_the_middle());
    f_all_wait("stroke");
    f_mouse(QEvent::MouseMove, {180, 130});
    f_mouse(QEvent::MouseButtonRelease, {180, 130});
    ASSERT_EQ(numBefore + 1u, f_strokes().size());
    EXPECT_EQ(CtDrawingElementType::Freehand, f_strokes().back().type);
    // and now it is the turn of the agent
    call_ok("edit_canvas", {{"id", id}, {"canvas_index", 0}, {"operations", json::array({stroke})}});
    EXPECT_EQ(numBefore + 2u, f_strokes().size());
    pOverlay->setDrawingMode(false);
}

// The user has this window open while he tries the connection
TEST_F(AgentServerGUI, ChangesWhileTheWindowWithTheCommandsIsOpen)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}, {"content", "the text"}, {"markdown", false}})["id"].get<int64_t>();
    _pWin->set_agent_server(&_server);
    const auto guard = scope_guard([this](void*) {
        CtDialogs::set_no_gui(true);
        _server.stop();
        _config().agentAccessEnabled = false;
        _pWin->set_agent_server(nullptr);
    });
    CtDialogs::set_no_gui(false);
    bool isOpen{false};
    QTimer::singleShot(50, [&]() {
        QWidget* const pWindow = QApplication::activeModalWidget();
        if (not pWindow) return;
        isOpen = true;
        const json insert{{"id", id}, {"text", " more"}};
        call_ok("insert_text", insert);
        EXPECT_TRUE(_pWin->is_user_busy()) << "the protected areas stay open and the file is not loaded again";
        {
            QMenu menu{pWindow};
            menu.addAction("one");
            menu.popup(QPoint{10, 10});
            EXPECT_NE(std::string::npos, call_err("insert_text", insert).find("try again")) << "a menu of it";
        }
        {
            QDialog dialog{pWindow};
            dialog.setModal(true);
            dialog.show();
            EXPECT_NE(std::string::npos, call_err("insert_text", insert).find("try again")) << "a window over it";
        }
        call_ok("insert_text", insert);
        pWindow->close();
    });
    _pWin->get_ct_actions()->toggle_agent_access();
    EXPECT_TRUE(isOpen);
    EXPECT_NE(std::string::npos, node_text(id).find("more more"));
}

TEST_F(AgentServerGUI, AMoveLeavesThePageOfTheUser)
{
    const auto f_add = [&](const char* name, const int64_t parentId) {
        return call_ok("add_node", {{"name", name}, {"parent_id", parentId}, {"content", "some words here"}, {"markdown", false}})["id"].get<int64_t>();
    };
    const int64_t pageId = f_add("Page", 0), groupId = f_add("Group", 0), noteId = f_add("Note", 0);
    const int64_t belowId = f_add("Below", pageId);
    const auto f_try = [&](const int64_t shownId, const int64_t movedId, const int64_t parentId) {
        _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(shownId));
        _pWin->get_text_view().setFocus();
        QApplication::processEvents();
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        pBuffer->select_range(pBuffer->get_iter_at_offset(10), pBuffer->get_iter_at_offset(5));
        const auto visited = _pWin->_visitedNodes;
        const int64_t oldParentId = store().get_node_from_node_id(movedId).parent() ? store().get_node_from_node_id(movedId).parent().get_node_id() : 0;
        call_ok("move_node", {{"id", movedId}, {"new_parent_id", parentId}});
        EXPECT_EQ(shownId, _pWin->curr_tree_iter().get_node_id());
        EXPECT_EQ(pBuffer, _pWin->get_text_view().get_buffer());
        EXPECT_EQ(10, pBuffer->cursor().position());
        EXPECT_EQ(5, pBuffer->cursor().anchor());
        EXPECT_EQ(visited, _pWin->_visitedNodes);
        EXPECT_TRUE(_pWin->get_text_view().hasFocus());
        // what the user types goes on in the page, and is a step of its own
        GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), "X");
        EXPECT_EQ("some X here", pBuffer->get_text().raw());
        bridge().undo();
        EXPECT_EQ("some words here", pBuffer->get_text().raw());
        bridge().undo();
        const CtTreeIter parentIter = store().get_node_from_node_id(movedId).parent();
        EXPECT_EQ(oldParentId, parentIter ? parentIter.get_node_id() : 0);
    };
    f_try(pageId, noteId, groupId);
    f_try(pageId, noteId, pageId);
    f_try(pageId, pageId, groupId);  // the page itself
    f_try(belowId, pageId, groupId); // the one above it
}

// What an agent changes in the page of the user leaves the cursor and the selection at their text
TEST_F(AgentServerGUI, AnEditLeavesTheCursorAtItsText)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(id));
    _pWin->get_text_view().setFocus();
    QApplication::processEvents();
    // [ and | are the two ends of the selection, | the cursor. @ is an object
    const auto f_try = [&](std::string from, const std::string& tool, json args, const std::string& to) {
        const auto f_take = [](std::string& text, const char mark) {
            const size_t place = text.find(mark);
            if (std::string::npos != place) text.erase(place, 1);
            return place;
        };
        std::string plain = from;
        size_t cursor = f_take(plain, '|');
        size_t bound = f_take(plain, '[');
        if (std::string::npos == bound) bound = cursor;
        else if (bound < cursor) --cursor;
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        const size_t object = plain.find('@');
        call_ok("set_node_content", {{"id", id}, {"content", str::replace(plain, "@", "")}, {"markdown", false}});
        if (std::string::npos != object) (void)insert_rich_table(_pWin, {{CtCellContent{}}}, 60, static_cast<int>(object));
        pBuffer->select_range(pBuffer->get_iter_at_offset(static_cast<int>(cursor)), pBuffer->get_iter_at_offset(static_cast<int>(bound)));
        args["id"] = id;
        call_ok(tool, args);
        const auto f_now = [&]() {
            std::string text = str::replace(pBuffer->get_slice(pBuffer->begin(), pBuffer->end()).raw(), "\xEF\xBF\xBC", "@");
            const int nowCursor = pBuffer->cursor().position(), nowBound = pBuffer->cursor().anchor();
            text.insert(static_cast<size_t>(nowCursor), "|");
            if (nowBound != nowCursor) text.insert(static_cast<size_t>(nowBound + (nowBound > nowCursor ? 1 : 0)), "[");
            return text;
        };
        EXPECT_EQ(to, f_now()) << tool << " in " << from;
        EXPECT_EQ(pBuffer->cursor().position(), _pWin->get_text_view().textCursor().position());
        EXPECT_EQ(pBuffer->cursor().anchor(), _pWin->get_text_view().textCursor().anchor());
        EXPECT_TRUE(_pWin->get_text_view().hasFocus());
        bridge().undo();
        EXPECT_EQ(plain, str::replace(pBuffer->get_slice(pBuffer->begin(), pBuffer->end()).raw(), "\xEF\xBF\xBC", "@")) << tool;
    };
    const auto f_replace = [](const char* from, const char* to) { return json{{"old_text", from}, {"new_text", to}, {"replace_all", true}}; };
    f_try("one two\nthree four|", "replace_text", f_replace("one", "a longer one"), "a longer one two\nthree four|");
    f_try("one two\nthr|ee four", "replace_text", f_replace("four", "4"), "one two\nthr|ee 4");
    f_try("ab ab | ab ab", "replace_text", f_replace("ab", "abcd"), "abcd abcd | abcd abcd");
    f_try("ab [ab ab| ab", "replace_text", f_replace("ab", "x"), "x [x x| x");
    f_try("ab |ab ab[ ab", "replace_text", f_replace("ab", "x"), "x |x x[ x");
    f_try("one wo|rd", "replace_text", f_replace("word", "w"), "one w|");
    f_try("Dear Ann|", "insert_text", {{"text", "\nPS"}, {"markdown", false}}, "Dear Ann|\nPS");
    f_try("Dear Ann|", "insert_text", {{"text", "Title\n"}, {"markdown", false}, {"position", "start"}}, "Title\nDear Ann|");
    f_try("one two| three", "format_text", {{"text", "one"}, {"set", {{"bold", true}}}}, "one two| three");
    f_try("one [two| three", "format_text", {{"text", "three"}, {"set", {{"heading", 1}}}}, "one [two| three");
    f_try("one two|", "insert_object", {{"kind", "anchor"}, {"properties", {{"name", "a"}}}, {"position", "start"}}, "@one two|");
    f_try("one @two|", "delete_object", {{"object_index", 0}, {"expect_kind", "table"}}, "one two|");
    f_try("one @two|", "edit_table", {{"object_index", 0}, {"expect_kind", "table"}, {"operations", {{{"op", "insert_row"}, {"row", 0}}}}}, "one @two|");
    const auto f_content = [](const char* text) { return json{{"content", text}, {"markdown", false}}; };
    f_try("first\nsecond line|\nthird", "set_node_content", f_content("FIRST\nnew\nsecond line\nTHIRD"), "FIRST\nnew\nsecond line|\nTHIRD");
    f_try("first\n[second| line\nthird", "set_node_content", f_content("1\nsecond line\n3"), "1\n[second| line\n3");
    f_try("same\na\nsame|\nb", "set_node_content", f_content("x\nsame\nA\nsame\nB"), "x\nsame\nA\nsame|\nB");
    f_try("one\ntwo\nend|", "set_node_content", f_content("one\nend"), "one\nend|");
    f_try("one\ngone|\nend", "set_node_content", f_content("ONE\nEND"), "ONE\nEND|");
    f_try("text|", "set_node_content", f_content(""), "|");
    f_try("|", "set_node_content", f_content("text"), "|text");
    f_try("|", "insert_text", {{"text", "text"}, {"markdown", false}}, "|text");
}

// The cursor can also be in a cell
TEST_F(AgentServerGUI, AnEditLeavesTheCursorInItsCell)
{
    const int64_t id = call_ok("add_node", {{"name", "Page"}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(id));
    QApplication::processEvents();
    const json row{{"op", "insert_row"}, {"row", 0}, {"cells", {"n1", "n2"}}};
    const json cell{{"op", "set_cell"}, {"row", 1}, {"col", 1}, {"text", "x four"}};
    const auto f_table = [](const json& op) { return json{{"object_index", 0}, {"expect_kind", "table"}, {"operations", json::array({op})}}; };
    // the change of the agent, and the text of the cell after the user has typed X
    const std::vector<std::tuple<std::string, json, std::string>> cases{
        {"insert_text", {{"text", "new\n"}, {"position", "start"}, {"markdown", false}}, "foXur"},
        {"insert_text", {{"text", "\nnew"}, {"markdown", false}}, "foXur"},
        {"replace_text", {{"old_text", "fore"}, {"new_text", "x"}}, "foXur"},
        {"edit_table", f_table(row), "foXur"},
        {"edit_table", f_table(cell), "x foXur"},
        {"edit_table", f_table({{"op", "move_row"}, {"row", 1}, {"to", 0}}), "foXur"},
        {"set_node_content", {{"format", "xml"}, {"content", "<rich_text>BEFORE\n</rich_text><table is_rich=\"1\" col_min=\"60\" col_max=\"60\" col_widths=\"\">"
            "<row><cell><rich_text>three</rich_text></cell><cell><rich_text>four</rich_text></cell></row>"
            "<row><cell><rich_text>1</rich_text></cell><cell><rich_text>2</rich_text></cell></row></table><rich_text>\nAFTER</rich_text>"}}, "foXur"}};
    for (const auto& [tool, given, expected] : cases) {
        call_ok("set_node_content", {{"id", id}, {"content", "before\n\nafter"}, {"markdown", false}});
        call_ok("insert_object", {{"id", id}, {"kind", "table"}, {"position", "before"}, {"anchor_text", "\nafter"},
                                  {"properties", {{"rows", json::array({json::array({"one", "two"}), json::array({"three", "fur"})})}}}});
        const auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_offset(7)));
        ASSERT_TRUE(pTable);
        CtTextView* const pView = pTable->get_cell_view(1, 1);
        pView->setFocus();
        QApplication::processEvents();
        pView->get_buffer()->place_cursor(pView->get_buffer()->get_iter_at_offset(1));
        GuiEventSimulator::simulate_text_typed(pView, "o"); // not a step yet
        json args = given;
        args["id"] = id;
        const std::string before = str::replace(call_ok("read_node", {{"id", id}})["text"].get<std::string>(), "fur", "four");
        call_ok(tool, args);
        auto pNow = dynamic_cast<CtTextView*>(_pWin->focusWidget());
        ASSERT_TRUE(pNow) << tool;
        ASSERT_TRUE(pNow->is_table_cell()) << tool << given;
        const size_t numSteps = bridge().getUndoStackDescriptions().size();
        GuiEventSimulator::simulate_text_typed(pNow, "X");
        EXPECT_EQ(expected, pNow->get_buffer()->get_text().raw()) << tool << given;
        EXPECT_NE(std::string::npos, node_text(id).find(expected)) << tool << given;
        bridge().undo();
        EXPECT_EQ(numSteps, bridge().getUndoStackDescriptions().size()) << tool << given;
        EXPECT_EQ(std::string::npos, node_text(id).find("X")) << tool << given;
        bridge().undo();
        EXPECT_EQ(before, call_ok("read_node", {{"id", id}})["text"].get<std::string>()) << tool << given;
    }
}

// The line of the cursor stays at its place on the screen
TEST_F(AgentServerGUI, AnEditAboveDoesNotScrollTheCursorAway)
{
    std::string lines;
    for (int i = 0; i < 300; ++i) lines += ct_format("line {}\n", i);
    const int64_t id = call_ok("add_node", {{"name", "Page"}, {"content", lines}, {"markdown", false}})["id"].get<int64_t>();
    _pWin->get_tree_view().set_cursor_safe(store().get_node_from_node_id(id));
    QApplication::processEvents();
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    CtTextView& view = _pWin->get_text_view();
    pBuffer->place_cursor(pBuffer->get_iter_at_offset(static_cast<int>(pBuffer->get_text().find("line 150"))));
    _pWin->text_scroll_to(_pWin->text_scroll_pos() + view.cursorRect().top() - 100);
    QApplication::processEvents();
    const int top = view.cursorRect().top();
    ASSERT_TRUE(view.viewport()->rect().contains(view.cursorRect()));
    const std::string more(40, '\n');
    call_ok("insert_text", {{"id", id}, {"text", more}, {"position", "start"}, {"markdown", false}});
    EXPECT_NEAR(top, view.cursorRect().top(), 2);
    call_ok("insert_text", {{"id", id}, {"text", more}, {"markdown", false}});
    EXPECT_NEAR(top, view.cursorRect().top(), 2);
    // the user reads another part of the page
    _pWin->text_scroll_to(0);
    QApplication::processEvents();
    call_ok("insert_text", {{"id", id}, {"text", more}, {"markdown", false}});
    EXPECT_EQ(0, _pWin->text_scroll_pos());
}
