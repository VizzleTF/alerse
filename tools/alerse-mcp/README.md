# alerse-mcp

Connects an MCP client to Alerse's built-in MCP server
([ADR-0004](../../docs/adr/0004-agent-mcp.md)). It joins the client's stdin and
stdout to the browser's socket and starts Alerse in the background when the
socket is not there. On Windows the browser listens on a loopback TCP port
instead: the file `AgentEndpoint` in the user data directory holds the port and
a random token, which the shim sends as its first line.

## Build

```sh
cd tools/alerse-mcp && go build -o alerse-mcp .
```

## Add to Claude Code

The builds carry the shim:

| Platform | Path |
| --- | --- |
| macOS | `/Applications/Alerse.app/Contents/MacOS/alerse-mcp` |
| Windows | `%LOCALAPPDATA%\Alerse\User Data\alerse-mcp.exe`, copied there by Alerse when Agents is on |

```sh
claude mcp add -s user alerse -- /Applications/Alerse.app/Contents/MacOS/alerse-mcp
```

In PowerShell on Windows:

```powershell
claude mcp add -s user alerse -- "$env:LOCALAPPDATA\Alerse\User Data\alerse-mcp.exe"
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
| `-socket` | `~/Library/Application Support/Alerse/AgentSocket` on macOS, `$XDG_CONFIG_HOME/alerse/AgentSocket` on Linux, `%LOCALAPPDATA%\Alerse\User Data\AgentEndpoint` on Windows | The socket, or on Windows the endpoint file. `ALERSE_AGENT_SOCKET` overrides the default. |
| `-wait` | `30s` | How long to wait for Alerse to start. |
