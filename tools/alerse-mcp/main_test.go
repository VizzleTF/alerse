// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package main

import (
	"bufio"
	"bytes"
	"errors"
	"net"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

// listen starts a server that answers each line with "echo: " and the line.
func listen(t *testing.T, path string) net.Listener {
	t.Helper()
	l, err := net.Listen("unix", path)
	if err != nil {
		t.Fatal(err)
	}
	go func() {
		for {
			c, err := l.Accept()
			if err != nil {
				return
			}
			go func() {
				defer c.Close()
				s := bufio.NewScanner(c)
				for s.Scan() {
					c.Write([]byte("echo: " + s.Text() + "\n"))
				}
			}()
		}
	}()
	t.Cleanup(func() { l.Close() })
	return l
}

func TestPipeCopiesBothWays(t *testing.T) {
	path := filepath.Join(t.TempDir(), socketName)
	listen(t, path)
	conn, err := connect(path, time.Second, func() error { t.Fatal("launched a running browser"); return nil })
	if err != nil {
		t.Fatal(err)
	}
	var out bytes.Buffer
	in := strings.NewReader("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\n")
	if err := pipe(conn, in, &out); err != nil {
		t.Fatal(err)
	}
	want := "echo: {\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\n"
	if out.String() != want {
		t.Fatalf("got %q, want %q", out.String(), want)
	}
}

func TestConnectLaunchesAndWaits(t *testing.T) {
	path := filepath.Join(t.TempDir(), socketName)
	launched := false
	conn, err := connect(path, 5*time.Second, func() error {
		launched = true
		// The browser opens its socket a moment after it starts.
		go func() {
			time.Sleep(300 * time.Millisecond)
			listen(t, path)
		}()
		return nil
	})
	if err != nil {
		t.Fatal(err)
	}
	conn.Close()
	if !launched {
		t.Fatal("did not launch")
	}
}

func TestConnectGivesUp(t *testing.T) {
	path := filepath.Join(t.TempDir(), socketName)
	_, err := connect(path, 300*time.Millisecond, func() error { return nil })
	if err == nil || !strings.Contains(err.Error(), "no agent socket") {
		t.Fatalf("got %v", err)
	}
	_, err = connect(path, time.Second, func() error { return errors.ErrUnsupported })
	if err == nil || !strings.Contains(err.Error(), "could not be started") {
		t.Fatalf("got %v", err)
	}
}
