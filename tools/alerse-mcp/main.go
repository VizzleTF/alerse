// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Command alerse-mcp connects an MCP client that speaks stdio (Claude Code,
// Claude Desktop) to the MCP server built into Alerse
// (docs/adr/0004-agent-mcp.md). It copies bytes both ways between its
// stdin/stdout and the browser's socket, so the protocol lives in the browser
// alone. When Alerse is not running it starts it and waits for the socket.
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
	"time"
)

// socketName is the socket's file in Alerse's user data directory
// (chrome/browser/alerse_agent/alerse_agent_server.cc).
const socketName = "AgentSocket"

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
	conn, err := connect(path, *wait, launchAlerse)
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
	default:
		return "", fmt.Errorf("the agent socket is not available on %s yet", runtime.GOOS)
	}
}

// connect dials the socket; when nothing listens it starts Alerse once and
// retries until `wait` runs out.
func connect(path string, wait time.Duration, launch func() error) (net.Conn, error) {
	conn, err := net.Dial("unix", path)
	if err == nil {
		return conn, nil
	}
	if launchErr := launch(); launchErr != nil {
		return nil, fmt.Errorf("Alerse is not running and could not be started: %w", launchErr)
	}
	deadline := time.Now().Add(wait)
	for time.Now().Before(deadline) {
		time.Sleep(250 * time.Millisecond)
		if conn, err = net.Dial("unix", path); err == nil {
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
		if unix, ok := conn.(*net.UnixConn); ok {
			unix.CloseWrite()
		}
	}()
	_, err := io.Copy(out, conn)
	return err
}
