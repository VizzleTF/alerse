// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_update/alerse_auto_update_win.h"

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace alerse {
namespace {

TEST(AlerseAutoUpdateTest, TellsInstalledFromPortableBuilds) {
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  const base::FilePath application =
      dir.GetPath().Append(L"Alerse").Append(L"Application");
  const base::FilePath exe = application.Append(L"chrome.exe");
  const base::FilePath installer =
      application.Append(L"158.0.8127.8830").Append(L"Installer");
  ASSERT_TRUE(base::CreateDirectory(installer));

  // No setup.exe: the portable zip, or a build run from its output folder.
  EXPECT_FALSE(IsInstalledBuild(exe, "158.0.8127.8830"));
  ASSERT_TRUE(base::WriteFile(installer.Append(L"setup.exe"), ""));
  EXPECT_TRUE(IsInstalledBuild(exe, "158.0.8127.8830"));
  EXPECT_FALSE(IsInstalledBuild(exe, "158.0.8127.8831"));
  EXPECT_FALSE(IsInstalledBuild(application.Append(L"other.exe"),
                                "158.0.8127.8830"));
}

TEST(AlerseAutoUpdateTest, InstallerExitCodes) {
  EXPECT_TRUE(IsInstallerSuccess(0));   // FIRST_INSTALL_SUCCESS
  EXPECT_TRUE(IsInstallerSuccess(2));   // NEW_VERSION_UPDATED
  EXPECT_TRUE(IsInstallerSuccess(30));  // IN_USE_UPDATED
  EXPECT_FALSE(IsInstallerSuccess(4));  // HIGHER_VERSION_EXISTS
  EXPECT_FALSE(IsInstallerSuccess(7));  // INSTALL_FAILED
  EXPECT_FALSE(IsInstallerSuccess(-1));
}

}  // namespace
}  // namespace alerse
