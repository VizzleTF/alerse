# alerse-mcp

Connects an MCP client to Alerse's built-in MCP server
([ADR-0004](../../docs/adr/0004-agent-mcp.md)). It joins the client's stdin and
stdout to the browser's socket and starts Alerse in the background when the
socket is not there. macOS and Linux only.

## Build

```sh
cd tools/alerse-mcp && go build -o alerse-mcp .
```

## Add to Claude Code

```sh
claude mcp add alerse -- /path/to/alerse-mcp
```

For Claude Desktop, add it to `claude_desktop_config.json`:

```json
{ "mcpServers": { "alerse": { "command": "/path/to/alerse-mcp" } } }
```

Turn on Agents in Alerse's settings (General) and restart Alerse first.
The first tool call shows a dialog in Alerse asking to allow the client.

## Options

| Flag | Default | Meaning |
| --- | --- | --- |
| `-socket` | `~/Library/Application Support/Alerse/AgentSocket` on macOS, `$XDG_CONFIG_HOME/alerse/AgentSocket` on Linux | The socket. `ALERSE_AGENT_SOCKET` overrides the default. |
| `-wait` | `30s` | How long to wait for Alerse to start. |
