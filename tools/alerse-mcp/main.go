// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Command alerse-mcp connects an MCP client that speaks stdio (Claude Code,
// Claude Desktop) to the MCP server built into Alerse
// (docs/adr/0004-agent-mcp.md). It copies bytes both ways between its
// stdin/stdout and the browser's socket, so the protocol lives in the browser
// alone. When Alerse is not running it starts it and waits for the socket.
// On Windows the browser listens on a loopback TCP port instead and writes
// the port and a token to the file AgentEndpoint; the token is the first line
// a connection sends.
//
// Usage: alerse-mcp [-socket PATH] [-wait DURATION]
package main

import (
	"errors"
	"flag"
	"fmt"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"time"
)

// socketName is the socket's file in Alerse's user data directory, and
// endpointName the file with the port and the token on Windows
// (chrome/browser/alerse_agent/alerse_agent_server.h).
const (
	socketName   = "AgentSocket"
	endpointName = "AgentEndpoint"
)

func main() {
	socket := flag.String("socket", "", "the browser's agent socket (default: in Alerse's user data directory)")
	wait := flag.Duration("wait", 30*time.Second, "how long to wait for Alerse to start")
	flag.Parse()

	path := *socket
	if path == "" {
		path = os.Getenv("ALERSE_AGENT_SOCKET")
	}
	if path == "" {
		var err error
		if path, err = defaultSocketPath(); err != nil {
			fail(err)
		}
	}
	dial := func() (net.Conn, error) { return net.Dial("unix", path) }
	if runtime.GOOS == "windows" {
		dial = func() (net.Conn, error) { return dialEndpoint(path) }
	}
	conn, err := connect(path, dial, *wait, launchAlerse)
	if err != nil {
		fail(err)
	}
	if err := pipe(conn, os.Stdin, os.Stdout); err != nil {
		fail(err)
	}
}

// fail reports on stderr, which MCP clients log; stdout carries only the
// protocol.
func fail(err error) {
	fmt.Fprintln(os.Stderr, "alerse-mcp:", err)
	os.Exit(1)
}

func defaultSocketPath() (string, error) {
	switch runtime.GOOS {
	case "darwin":
		home, err := os.UserHomeDir()
		if err != nil {
			return "", err
		}
		return filepath.Join(home, "Library", "Application Support", "Alerse", socketName), nil
	case "linux":
		dir, err := os.UserConfigDir()
		if err != nil {
			return "", err
		}
		return filepath.Join(dir, "alerse", socketName), nil
	case "windows":
		dir, err := os.UserCacheDir() // %LOCALAPPDATA%
		if err != nil {
			return "", err
		}
		return filepath.Join(dir, "Alerse", "User Data", endpointName), nil
	default:
		return "", fmt.Errorf("the agent socket is not available on %s yet", runtime.GOOS)
	}
}

// dialEndpoint reads the port and the token from the endpoint file, connects
// to the port on the loopback address and sends the token.
func dialEndpoint(path string) (net.Conn, error) {
	data, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	port, token, ok := strings.Cut(strings.TrimSpace(string(data)), " ")
	if !ok || port == "" || token == "" {
		return nil, fmt.Errorf("%s is not a port and a token", path)
	}
	conn, err := net.Dial("tcp", net.JoinHostPort("127.0.0.1", port))
	if err != nil {
		return nil, err
	}
	if _, err := io.WriteString(conn, token+"\n"); err != nil {
		conn.Close()
		return nil, err
	}
	return conn, nil
}

// connect dials the browser; when nothing listens it starts Alerse once and
// retries until `wait` runs out. `path` names the socket in errors.
func connect(path string, dial func() (net.Conn, error), wait time.Duration, launch func() error) (net.Conn, error) {
	conn, err := dial()
	if err == nil {
		return conn, nil
	}
	if launchErr := launch(); launchErr != nil {
		return nil, fmt.Errorf("Alerse is not running and could not be started: %w", launchErr)
	}
	deadline := time.Now().Add(wait)
	for time.Now().Before(deadline) {
		time.Sleep(250 * time.Millisecond)
		if conn, err = dial(); err == nil {
			return conn, nil
		}
	}
	return nil, fmt.Errorf("no agent socket at %s after %s (is the agent on in Alerse's settings?): %w", path, wait, err)
}

func launchAlerse() error {
	switch runtime.GOOS {
	case "darwin":
		// -g: in the background, the client keeps the focus.
		return exec.Command("open", "-g", "-a", "Alerse").Run()
	case "linux":
		cmd := exec.Command("alerse")
		if err := cmd.Start(); err != nil {
			return err
		}
		return cmd.Process.Release()
	case "windows":
		// the per-user install; a portable copy has to be started by hand
		dir, err := os.UserCacheDir()
		if err != nil {
			return err
		}
		cmd := exec.Command(filepath.Join(dir, "Alerse", "Application", "chrome.exe"))
		detach(cmd)
		if err := cmd.Start(); err != nil {
			return err
		}
		return cmd.Process.Release()
	default:
		return errors.ErrUnsupported
	}
}

// pipe copies stdin to the socket and the socket to stdout. The client
// closing stdin half-closes the socket, and the browser closes it once it has
// answered what it was sent; the session ends when the socket closes, also
// when the browser quits first.
func pipe(conn net.Conn, in io.Reader, out io.Writer) error {
	defer conn.Close()
	go func() {
		io.Copy(conn, in)
		if half, ok := conn.(interface{ CloseWrite() error }); ok {
			half.CloseWrite()
		}
	}()
	_, err := io.Copy(out, conn)
	return err
}
