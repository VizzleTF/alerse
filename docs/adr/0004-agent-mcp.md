# ADR-0004: A built-in MCP server for agents

Status: proposed, 2026-12-07. Phase 1 is in the tree on macOS and Linux; it was
not compiled or run yet. On Windows it listens on a loopback port (below).

## Context

The owner wants every Claude session (Claude Code, Claude Desktop, and cloud
sessions bridged by Desktop) to open tabs in Alerse and work with the tabs that
are already open, without an extension and without a remote debugging port.

The options were:

- Claude in Chrome: an extension with a native messaging host. It acts in one
  profile, while each Alerse Space is a profile, and it reaches only the session
  that started it.
- chrome-devtools-mcp or Playwright MCP over `--remote-debugging-port`: any local
  process gets full control of every Space, logins included, and nothing in the
  browser shows it or asks.
- A server inside the browser process that speaks MCP, knows Spaces, link routes
  and pinned items, and asks the user before it acts.

## Decision

We will run an MCP server in the browser process (`chrome/browser/alerse_agent/`).

Transport. The server listens on a Unix socket, `AgentSocket` in the user data
directory, mode 0600, and accepts only peers with the browser's euid
(`net::UnixDomainServerSocket`). A connection carries newline-delimited JSON-RPC,
as the MCP stdio transport does, and is one MCP session. `tools/alerse-mcp`, a
small Go binary, joins an MCP client's stdio to the socket and launches Alerse in
the background when the socket is missing. The socket I/O runs on its own IO
thread; tools run on the UI thread.

Windows. Chromium's `net` has no Unix domain sockets or named pipe server on
Windows, and an overlapped named pipe server would be new I/O code that cannot
be tested outside a Windows build. The server listens on `127.0.0.1` on a port
the system picks (`net::TCPServerSocket`) and writes the port and a 32-byte
random token to `AgentEndpoint` in the user data directory, which only the user
can read; a connection's first line must be the token, or it is closed. The
trust boundary stays the user account, as with the socket. `alerse-mcp.exe`
ships in the version directory, which every update renames, so the browser
copies it to the user data directory at start, renaming a copy that a client
is running.

Protocol. `initialize` negotiates 2025-11-25, 2025-06-18 or 2025-03-26; `ping`,
`tools/list` and `tools/call` follow. Batches are refused. `server/discover` of
the stateless 2026-07-28 draft gets the same server info.

Tools. `list_spaces`, `list_tabs`, `get_active_tab`, `open_tab`, `navigate`,
`close_tab`, `focus_tab`, `switch_space`, `get_page_text`, `search_history`,
`search_pinned`, `edit_pinned`. A tab's id is its `TabHandle`; a Space's id is its profile
directory. `open_tab` follows link routes, else opens in a Space named Claude that
Alerse creates on first use, in the background by default. `navigate` and
`close_tab` work only on tabs the agent opened. `get_page_text` reads
`document.body.innerText` in an isolated world, only on http and https pages.
`search_pinned` gives each pinned item its bookmark id and, on request, how
often and when its address was last visited. `edit_pinned` adds, moves, renames
and removes pinned items of one Space in a batch through the `BookmarkModel`, so
sync sees ordinary edits; no level allows it, so the user is asked for every
batch, with the new folders and the removed items named.

Permissions. A client is named by the `clientInfo.name` it sends. The first call
of a new client asks the user to allow it; a yes is kept in the `Local State` pref
`alerse.agent.clients`, a no only until restart. Each Space has a level for each
client: none, meta (Spaces, tabs, history, pinned), open (open and show pages)
and read (read pages). An approved client has read in the Claude Space and meta
elsewhere. An action above the level asks the user, naming the client, the Space
and the page; a yes raises the level for that Space. The server is off by
default; `alerse.agent.enabled`, a switch on the General settings page, turns
it on from the next start.

## Consequences

- Any Claude session on the machine can drive Alerse with one line of MCP config
  (`alerse-mcp`), and cloud sessions through Claude Desktop's local servers.
- The trust boundary is the user account: any process of the user can connect,
  and `clientInfo.name` is what it says it is. The approval dialogs guard against
  a mistaken agent, not a hostile local process, which could read the profile
  files anyway.
- Page text goes to the model; the tool's description tells it the text is data.

Left for later phases: a settings page with the clients and their levels and an
audit log (`chrome://alerse-agent`); a per-tab "Share with Claude"; clicking and
typing in pages through an in-process DevTools session (`act` level); Windows
bundling `alerse-mcp` on Linux; a relay in
alerse-sync for cloud sessions without Desktop.

## Alternatives considered

- Extension plus native messaging: needs installing per Space, and Chromium's
  extension APIs do not know Spaces or pinned items.
- A remote debugging port: no consent, and every page of every Space is exposed.
- Streamable HTTP on localhost: any web page can try to reach it, and DNS
  rebinding and Origin checks add attack surface a socket file does not have.
