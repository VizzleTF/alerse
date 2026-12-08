// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

//go:build !windows

package main

import "os/exec"

func detach(cmd *exec.Cmd) {}
