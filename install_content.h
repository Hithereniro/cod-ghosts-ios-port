// The second disc of Call of Duty: Ghosts, the "Install Disc", holds one content package
// (content/0000000000000000/415608FC/00000002/8C7CB7BEC20F69AFB35D9D2461CD7C528BD1714141, 2.1 GB)
// that a console installs before playing: every mission's loading movie, the films shown on
// screens inside the missions, and one image file. This port runs the Game Disc, so the host
// installs the package instead: copy the file into the app root under its own name and the next
// launch installs it.

#pragma once

#include <chrono>
#include <filesystem>
#include <system_error>

#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/path_settings.h>
#include <rex/xam/content_manager.h>

namespace codghosts {

inline constexpr const char* kInstallPackage = "8C7CB7BEC20F69AFB35D9D2461CD7C528BD1714141";

// Installs <app root>/<package> into the profile-independent content store whenever that file is
// present, replacing an earlier install, then deletes the copied file. Copying the package in
// again is how an install is repaired. A failed install leaves the earlier one and the file in
// place. Runs before the guest starts.
inline void InstallDiscContent(rex::kernel::TitleRuntime& title,
                               const std::filesystem::path& app_root) {
  const std::filesystem::path installed = REX_PATHS().user_root.Get() / "0000000000000000" /
                                          "415608FC" / "00000002" / kInstallPackage;
  const std::filesystem::path source = app_root / kInstallPackage;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(source, ec)) {
    if (!std::filesystem::is_directory(installed, ec)) {
      REXLOG_WARN("The Install Disc's content is not installed and '{}' is missing",
                  source.string());
    }
    return;
  }
  REXLOG_INFO("Installing the Install Disc's content from '{}'", source.string());
  const auto start = std::chrono::steady_clock::now();
  rex::xam::InstallOptions options;
  options.require_running_title = false;
  options.extract = true;
  auto result = title.GetContentManager().InstallContent(source, options);
  if (!result) {
    REXLOG_ERROR("Content install failed: {}", result.error().GetDescription());
    return;
  }
  std::filesystem::remove(source, ec);
  REXLOG_INFO("Content installed to '{}' in {} ms", installed.string(),
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - start)
                  .count());
}

}  // namespace codghosts
