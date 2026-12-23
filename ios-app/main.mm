#import "background_shaders.h"
#import <Foundation/Foundation.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <vector>

#include <rex/app/title_app.h>
#include <rex/apu/audio_system.h>
#include <rex/logging/log_category.h>
#include <rex/ui/ui_system.h>

#include "codghosts_init.h"
#include "install_content.h"
#include "renderer_options.h"
#include "shader_store_seed.h"
#include "game_overlay.h"
#include "ghost_log.h"
#include "game_settings.h"

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_main.h>

namespace {

// What installing the shipped shader store did, logged once logging is up.
std::vector<std::string> g_shader_store_seeding;

class CodghostsApp final : public rex::app::TitleApp {
 public:
  CodghostsApp() : TitleApp("codghosts", kPPCImageConfig) {
    codghosts::ConfigureShaders(background_shaders::Enabled(codghosts::kBackgroundByDefault));
  }

 protected:
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    ghostlog::Milestone("title-launch", "install-content and shader-store seeding follow");
    codghosts::InstallDiscContent(title, root.Get());
    for (const std::string& line : g_shader_store_seeding) {
      REXLOG_INFO("Shader store: {}", line);
      ghostlog::Verdict("PASS", "shader-store", line);
    }
    return TitleApp::OnTitleLaunch(title);
  }
};

// The direct Metal driver when the app bundles it, otherwise Vulkan on MoltenVK. Setting
// CODGHOSTS_GPU=vulkan in the environment selects Vulkan either way.
void AppendGraphicsDriver(std::vector<std::string>& settings) {
  NSString* metal = [NSBundle.mainBundle.privateFrameworksPath
      stringByAppendingPathComponent:@"librexgpu-xenos-metal.dylib"];
  const char* choice = std::getenv("CODGHOSTS_GPU");
  const bool vulkan = choice && std::string(choice) == "vulkan";
  const bool metal_present = [NSFileManager.defaultManager fileExistsAtPath:metal];
  ghostlog::Verdict(metal_present && !vulkan ? "PASS" : "ARMED", "graphics",
                    std::string("metal_driver_bundled=") + (metal_present ? "yes" : "no") +
                        " env_vulkan=" + (vulkan ? "yes" : "no") +
                        (metal_present && !vulkan
                             ? " selected=metal"
                             : " selected=vulkan-moltenvk (untested path per README)"));
  if (!vulkan && metal_present) {
    settings.emplace_back("--gpu.driver=metal");
    return;
  }
  for (const char* setting : {
           "--gpu.driver=vulkan",
           "--gpu.vulkan.async_skip_incomplete_frames=false",
           "--gpu.anisotropic_override=-1",
       }) {
    settings.emplace_back(setting);
  }
}

}  // namespace

int main(int argc, char** argv) {
  @autoreleasepool {
    NSURL* documents = [[NSFileManager defaultManager] URLsForDirectory:NSDocumentDirectory
                                                            inDomains:NSUserDomainMask].firstObject;
    const char* path = documents.fileSystemRepresentation;
    ghostlog::Init(path);
    NSSetUncaughtExceptionHandler([](NSException* exception) {
      ghostlog::CrashNote(std::string("uncaught exception ") +
                          (exception.name.UTF8String ?: "?") + ": " +
                          (exception.reason.UTF8String ?: "?"));
    });
    {
      NSProcessInfo* process = NSProcessInfo.processInfo;
      ghostlog::Verdict("ARMED", "device",
                        std::format("system={} model={} cores={} memory_gb={:.1f} thermal={} "
                                    "bundle={} version={} build={}",
                                    process.operatingSystemVersionString.UTF8String ?: "?",
                                    UIDevice.currentDevice.model.UTF8String ?: "?",
                                    process.activeProcessorCount,
                                    process.physicalMemory / 1073741824.0,
                                    int(process.thermalState),
                                    NSBundle.mainBundle.bundleIdentifier.UTF8String ?: "?",
                                    [[NSBundle.mainBundle
                                        objectForInfoDictionaryKey:@"CFBundleShortVersionString"]
                                        description].UTF8String ?: "?",
                                    [[NSBundle.mainBundle
                                        objectForInfoDictionaryKey:@"CFBundleVersion"]
                                        description].UTF8String ?: "?"));
    }
    ghostlog::Milestone("launch");
    if (!path) {
      ghostlog::Verdict("FAIL", "launch", "Documents directory not found");
      NSLog(@"Call of Duty: Ghosts could not find the app's Documents directory.");
      return 1;
    }

    const std::string root(path);
    std::vector<std::string> settings{
        "--app.root=" + root,
        "--title.game_root=" + root + "/COD Ghosts.iso",
        "--ui.sdl.high_pixel_density=false",
        "--apu.driver=remoteio",
        "--hid.shared_pads=true",
        // Xbox system dialogs (keyboard, message boxes) answer with their default instead of
        // showing the runtime's window, which touch and gamepad input do not reach.
        "--kernel.headless=true",
        // The runtime caps title memory at 480 MiB. The game goes over that while it boots (a thread's
        // stack could not be allocated and the title ended before its first logo).
        "--runtime.title_memory_mb=0",
    };
    AppendGraphicsDriver(settings);
    AppendGraphicsPreferences(settings);
    for (int i = 1; i < argc; ++i) {
      settings.emplace_back(argv[i]);
    }
    {
      const auto start = std::chrono::steady_clock::now();
      g_shader_store_seeding = shader_store::SeedFromBundle();
      g_shader_store_seeding.push_back(std::format(
          "seeding took {} ms", std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() - start)
                                    .count()));
    }
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    ghostlog::Milestone("runtime-init");
    CodghostsApp game;
    if (game.Init(rex::CLIArgList::Parse(settings))) {
      ghostlog::Verdict("PASS", "runtime-init", "game.Init returned true");
      GameOverlay* overlay = nil;
      if (const auto window = game.GetUI().GetNativeWindow();
          window && window->type == rex::NativeWindow::Type::kUIKit) {
        UIWindow* uiWindow = (__bridge UIWindow*)window->window;
        overlay = [[GameOverlay alloc] initWithGraphics:game.GetGraphics()];
        overlay.frame = uiWindow.bounds;
        [uiWindow addSubview:overlay];
        ghostlog::Verdict("PASS", "screen",
                          std::format("overlay attached window={:.0f}x{:.0f} scale={:.1f}",
                                      uiWindow.bounds.size.width, uiWindow.bounds.size.height,
                                      uiWindow.screen.scale));
      } else {
        ghostlog::Verdict("FAIL", "screen", "no UIKit window for overlay");
      }
      ghostlog::Milestone("guest-start", "menu/loading/cutscene/mission are guest screens; "
                                         "present+frame counters after this line pinpoint them");
      if (game.LaunchTitle()) {
        ghostlog::Verdict("PASS", "guest-start", "LaunchTitle returned true");
        auto audioReport = std::chrono::steady_clock::now();
        auto lastFrame = std::chrono::steady_clock::now();
        uint64_t audioUnderruns = 0;
        while (game.RunFrame()) {
          const auto frameNow = std::chrono::steady_clock::now();
          ghostlog::Frame(std::chrono::duration<double, std::milli>(frameNow - lastFrame).count());
          lastFrame = frameNow;
          @autoreleasepool {
            [overlay refresh];
          }
          // Every 5 s, log mix periods in which a game audio stream had nothing queued.
          if (const auto now = std::chrono::steady_clock::now();
              now - audioReport >= std::chrono::seconds(5)) {
            const rex::apu::AudioStats stats = game.GetAudio().GetStats();
            if (stats.underruns != audioUnderruns) {
              REXLOG_INFO("Audio: {} empty stream periods in the last 5 s; {} streams, {} frames "
                          "queued, latency {} us",
                          stats.underruns - audioUnderruns, stats.open_streams,
                          stats.queued_frames, stats.latency_us);
              audioUnderruns = stats.underruns;
            }
            audioReport = now;
          }
        }
      } else {
        ghostlog::Verdict("FAIL", "guest-start", "LaunchTitle returned false");
      }
      [overlay disconnect];
    } else {
      ghostlog::Verdict("FAIL", "runtime-init", "game.Init returned false");
    }
    const int shutdown = game.Shutdown();
    ghostlog::Verdict(shutdown == 0 ? "PASS" : "FAIL", "lifecycle",
                      std::format("shutdown code {}", shutdown));
    ghostlog::CleanExit();
    return shutdown;
  }
}
