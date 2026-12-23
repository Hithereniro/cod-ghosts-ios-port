// GhostLog: cheap, fail-safe, logging-only diagnostics for the COD Ghosts iOS port.
//
// Purpose: pinpoint black screens, lag/hitches, performance drops and crashes on Hamza's
// iPhone 11 Pro without changing any game behaviour, layout, quality, resolution or shader
// timing. Every verdict line carries build + session and one of PASS / FAIL / ARMED.
//
// Retrieval: Documents/ghosts-logs/ghostlog-<session>.txt inside the app container.
// Info.plist already sets UIFileSharingEnabled, so Hamza can copy it out with the Files app
// (On My iPhone -> COD Ghosts -> ghosts-logs) or Finder file sharing. No network, no new
// permissions. If the file cannot be opened, logging silently disables itself and the game
// runs exactly as before.
//
// Cost: verdicts/milestones are rare and flushed. Frames are only counted in memory; a summary
// line is written every 300 frames and a hitch line only past 50/100/250 ms thresholds
// (50 ms hitches are counted, not each logged). No per-frame file I/O, no pixel readback.
#pragma once

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ghostlog {

inline constexpr const char* kLogBuild = "6";        // matches CFBundleVersion in Info.plist.in
inline constexpr uint64_t kMaxLogBytes = 8ull << 20; // hard cap per session file
inline constexpr int kKeepSessions = 10;             // rotate only our own ghostlog-*.txt files

namespace detail {
inline std::atomic<int> g_fd{-1};
inline std::atomic<uint64_t> g_bytes{0};
inline std::atomic<uint64_t> g_frames{0};
inline std::atomic<uint64_t> g_presents{0};
inline std::atomic<int64_t> g_last_present_ms{0};
inline std::atomic<bool> g_clean_exit{false};
inline char g_session[64] = "unknown";
inline char g_path[1024] = "";
inline char g_marker_path[1024] = "";
inline char g_last_milestone[160] = "none";
inline std::chrono::steady_clock::time_point g_start = std::chrono::steady_clock::now();

inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now() - g_start)
      .count();
}

inline void CopyFixed(char* dst, size_t cap, const char* src) {
  if (!src) src = "";
  std::strncpy(dst, src, cap - 1);
  dst[cap - 1] = '\0';
}

// One write() per line: safe to call from any thread, and the only thing the signal
// handler below is allowed to do. Never throws, never blocks on a lock.
inline void WriteLine(const char* verdict, const char* area, const std::string& detail) {
  const int fd = g_fd.load(std::memory_order_relaxed);
  char head[512];
  const int n = std::snprintf(head, sizeof(head),
                              "GHOSTLOG %s build=%s session=%s t=%lldms area=%s last=%s frames=%llu presents=%llu ",
                              verdict, kLogBuild, g_session, (long long)NowMs(), area,
                              g_last_milestone,
                              (unsigned long long)g_frames.load(std::memory_order_relaxed),
                              (unsigned long long)g_presents.load(std::memory_order_relaxed));
  if (n <= 0) return;
  std::string line(head, std::min<size_t>(size_t(n), sizeof(head) - 1));
  line += detail;
  line += '\n';
  if (fd >= 0) {
    if (g_bytes.load(std::memory_order_relaxed) < kMaxLogBytes ||
        std::strcmp(verdict, "FAIL") == 0) {
      const ssize_t written = ::write(fd, line.data(), line.size());
      if (written > 0) g_bytes.fetch_add(uint64_t(written), std::memory_order_relaxed);
    }
  }
  // Mirror to the console log too; cheap at verdict rates and visible in Console.app.
  std::fwrite(line.data(), 1, line.size(), stderr);
}

inline void WriteMarker(const char* state) {
  if (!g_marker_path[0]) return;
  const int fd = ::open(g_marker_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) return;
  char buf[512];
  const int n = std::snprintf(buf, sizeof(buf),
                              "state=%s build=%s session=%s last=%s frames=%llu presents=%llu t=%lldms\n",
                              state, kLogBuild, g_session, g_last_milestone,
                              (unsigned long long)g_frames.load(std::memory_order_relaxed),
                              (unsigned long long)g_presents.load(std::memory_order_relaxed),
                              (long long)NowMs());
  if (n > 0) {
    const ssize_t ignored = ::write(fd, buf, size_t(n));
    (void)ignored;
  }
  ::close(fd);
}

inline void SignalHandler(int signal_number) {
  // Async-signal-safe only: fixed buffers, snprintf into stack, one write(), then die
  // with the original signal so crash reporting still sees the real cause.
  const int fd = g_fd.load(std::memory_order_relaxed);
  if (fd >= 0) {
    char buf[512];
    const int n = std::snprintf(
        buf, sizeof(buf),
        "GHOSTLOG FAIL build=%s session=%s area=crash signal=%d last=%s frames=%llu presents=%llu\n",
        kLogBuild, g_session, signal_number, g_last_milestone,
        (unsigned long long)g_frames.load(std::memory_order_relaxed),
        (unsigned long long)g_presents.load(std::memory_order_relaxed));
    if (n > 0) {
      const ssize_t ignored = ::write(fd, buf, size_t(n));
      (void)ignored;
    }
    ::fsync(fd);
  }
  std::signal(signal_number, SIG_DFL);
  std::raise(signal_number);
}

inline std::string ReadWholeFile(const char* path) {
  const int fd = ::open(path, O_RDONLY);
  if (fd < 0) return {};
  char buf[1024];
  const ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
  ::close(fd);
  if (n <= 0) return {};
  buf[n] = '\0';
  return std::string(buf, size_t(n));
}

inline void RotateOldSessions(const std::string& folder) {
  // Bounded rotation of ONLY our own ghostlog-*.txt files, newest kKeepSessions kept
  // (session names start with a unix timestamp, so name order is age order).
  DIR* dir = ::opendir(folder.c_str());
  if (!dir) return;
  std::vector<std::string> names;
  while (const dirent* entry = ::readdir(dir)) {
    const std::string name(entry->d_name);
    if (name.rfind("ghostlog-", 0) == 0 && name.size() > 4 &&
        name.compare(name.size() - 4, 4, ".txt") == 0) {
      names.push_back(name);
    }
  }
  ::closedir(dir);
  std::sort(names.begin(), names.end());
  while (int(names.size()) > kKeepSessions) {
    ::unlink((folder + "/" + names.front()).c_str());
    names.erase(names.begin());
  }
}
}  // namespace detail

inline const char* Session() { return detail::g_session; }
inline const char* Path() { return detail::g_path; }
inline uint64_t Frames() { return detail::g_frames.load(std::memory_order_relaxed); }
inline uint64_t Presents() { return detail::g_presents.load(std::memory_order_relaxed); }
inline const char* LastMilestone() { return detail::g_last_milestone; }

inline void Verdict(const char* verdict, const char* area, const std::string& detail_text) {
  detail::WriteLine(verdict, area, detail_text);
}

// A screen/phase transition: ARMED until a presented frame proves it drew (see Present()).
inline void Milestone(const char* name, const std::string& detail_text = "") {
  detail::CopyFixed(detail::g_last_milestone, sizeof(detail::g_last_milestone), name);
  detail::WriteLine("ARMED", "screen", std::string("milestone=") + name + " " + detail_text);
  detail::WriteMarker("alive");
}

inline void Heartbeat(const std::string& detail_text) {
  detail::WriteLine("ARMED", "heartbeat", detail_text);
  detail::WriteMarker("alive");
}

// Called by the Metal driver on guest output refresh (present path). First present after a
// milestone is the PASS that the screen drew; silence after ARMED pinpoints a black screen.
inline void Present() {
  const uint64_t count = detail::g_presents.fetch_add(1, std::memory_order_relaxed) + 1;
  detail::g_last_present_ms.store(detail::NowMs(), std::memory_order_relaxed);
  if (count == 1) {
    detail::WriteLine("PASS", "screen", "first-presented-frame");
    detail::WriteMarker("alive");
  }
}

// Called once per host frame from the app loop. Counts only; writes on hitches/summaries.
inline void Frame(double frame_ms) {
  static std::atomic<uint64_t> window_frames{0};
  static std::atomic<uint64_t> window_over50{0};
  static std::atomic<uint64_t> window_over100{0};
  static std::atomic<uint64_t> window_over250{0};
  static double window_total_ms = 0.0;   // app-loop thread only
  static double window_worst_ms = 0.0;   // app-loop thread only
  static int64_t last_hitch_log_ms = -100000;
  const uint64_t frame = detail::g_frames.fetch_add(1, std::memory_order_relaxed) + 1;
  if (frame == 1) {
    detail::WriteLine("PASS", "screen", "first-host-frame");
  }
  window_frames.fetch_add(1, std::memory_order_relaxed);
  window_total_ms += frame_ms;
  if (frame_ms > window_worst_ms) window_worst_ms = frame_ms;
  if (frame_ms > 50.0) window_over50.fetch_add(1, std::memory_order_relaxed);
  if (frame_ms > 100.0) window_over100.fetch_add(1, std::memory_order_relaxed);
  if (frame_ms > 250.0) window_over250.fetch_add(1, std::memory_order_relaxed);
  const int64_t now = detail::NowMs();
  if (frame_ms > 250.0 || (frame_ms > 100.0 && now - last_hitch_log_ms >= 1000)) {
    last_hitch_log_ms = now;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "hitch frame_ms=%.1f threshold=%s", frame_ms,
                  frame_ms > 250.0 ? ">250" : ">100");
    detail::WriteLine("FAIL", "lag", buf);
    detail::WriteMarker("alive");
  }
  if (window_frames.load(std::memory_order_relaxed) >= 300) {
    const uint64_t n = window_frames.exchange(0, std::memory_order_relaxed);
    char buf[384];
    std::snprintf(buf, sizeof(buf),
                  "window_frames=%llu avg_frame_ms=%.2f worst_frame_ms=%.1f over50=%llu over100=%llu over250=%llu",
                  (unsigned long long)n, n ? window_total_ms / double(n) : 0.0, window_worst_ms,
                  (unsigned long long)window_over50.exchange(0, std::memory_order_relaxed),
                  (unsigned long long)window_over100.exchange(0, std::memory_order_relaxed),
                  (unsigned long long)window_over250.exchange(0, std::memory_order_relaxed));
    detail::WriteLine("PASS", "performance", buf);
    detail::WriteMarker("alive");
    window_total_ms = 0.0;
    window_worst_ms = 0.0;
  }
}

// Black-screen watchdog check, called from the already-running 100 ms overlay refresh:
// if a milestone is ARMED and no present has happened for a bounded window, say so once
// per milestone. Presents continuing is reported by the performance windows above.
inline void CheckBlackScreen() {
  static char reported_for[160] = "";
  static int64_t milestone_armed_ms = 0;
  static char armed_name[160] = "";
  if (std::strcmp(armed_name, detail::g_last_milestone) != 0) {
    detail::CopyFixed(armed_name, sizeof(armed_name), detail::g_last_milestone);
    milestone_armed_ms = detail::NowMs();
    reported_for[0] = '\0';
    return;
  }
  const int64_t now = detail::NowMs();
  const int64_t last_present = detail::g_last_present_ms.load(std::memory_order_relaxed);
  if (now - milestone_armed_ms > 10000 && now - last_present > 10000 &&
      std::strcmp(reported_for, armed_name) != 0) {
    detail::CopyFixed(reported_for, sizeof(reported_for), armed_name);
    char buf[384];
    std::snprintf(buf, sizeof(buf),
                  "no-present-for-10s milestone=%s last_present_t=%lldms (black-screen suspect; "
                  "guest screen name is not exposed to the shell, last milestone is the pinpoint)",
                  armed_name, (long long)last_present);
    detail::WriteLine("FAIL", "black-screen", buf);
    detail::WriteMarker("alive");
  }
}

inline void CrashNote(const std::string& detail_text) {
  detail::WriteLine("FAIL", "crash", detail_text);
  const int fd = detail::g_fd.load(std::memory_order_relaxed);
  if (fd >= 0) ::fsync(fd);
  detail::WriteMarker("crashed");
}

inline void CleanExit() {
  detail::g_clean_exit.store(true, std::memory_order_relaxed);
  detail::WriteLine("PASS", "lifecycle", "clean-exit");
  detail::WriteMarker("clean");
}

// documents_path: app Documents directory. Safe to call once, early in main().
// Also honoured by the Metal driver dylib through the environment set here, so app and
// driver lines share one session and one file.
inline void Init(const char* documents_path) {
  using namespace detail;
  if (g_fd.load(std::memory_order_relaxed) >= 0) return;
  const char* env_path = std::getenv("GHOSTLOG_PATH");
  const char* env_session = std::getenv("GHOSTLOG_SESSION");
  std::string folder;
  if (env_path && *env_path) {
    CopyFixed(g_path, sizeof(g_path), env_path);
    if (env_session && *env_session) CopyFixed(g_session, sizeof(g_session), env_session);
    const std::string p(g_path);
    const size_t slash = p.find_last_of('/');
    folder = slash == std::string::npos ? "." : p.substr(0, slash);
  } else {
    if (!documents_path || !*documents_path) return;  // fail-safe: no logging, game unchanged
    folder = std::string(documents_path) + "/ghosts-logs";
    ::mkdir(folder.c_str(), 0755);
    std::snprintf(g_session, sizeof(g_session), "%lld-%d", (long long)std::time(nullptr),
                  int(::getpid()));
    std::snprintf(g_path, sizeof(g_path), "%s/ghostlog-%s.txt", folder.c_str(), g_session);
    ::setenv("GHOSTLOG_PATH", g_path, 1);
    ::setenv("GHOSTLOG_SESSION", g_session, 1);
  }
  std::snprintf(g_marker_path, sizeof(g_marker_path), "%s/last-session.txt", folder.c_str());
  const bool joining_existing_session = env_path && *env_path;
  const std::string previous = joining_existing_session ? std::string() : ReadWholeFile(g_marker_path);
  const int fd = ::open(g_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
  if (fd < 0) return;  // fail-safe
  g_fd.store(fd, std::memory_order_relaxed);
  for (int sig : {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP}) {
    std::signal(sig, &SignalHandler);
  }
  if (joining_existing_session) {
    WriteLine("ARMED", "launch", "joined existing GhostLog session (driver dylib)");
  } else if (!previous.empty()) {
    const bool clean = previous.find("state=clean") != std::string::npos;
    WriteLine(clean ? "PASS" : "FAIL", "previous-session",
              std::string(clean ? "previous session ended cleanly: "
                                : "previous session did NOT end cleanly (crash/kill/jetsam suspect): ") +
                  previous.substr(0, previous.find('\n')));
  } else {
    WriteLine("ARMED", "previous-session", "no previous session marker found");
  }
  WriteLine("ARMED", "launch", std::string("log file ") + g_path);
  RotateOldSessions(folder);
  WriteMarker("alive");
}

}  // namespace ghostlog
