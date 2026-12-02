// SPDX-License-Identifier: GPL-2.0-or-later
// Startup timing: every "[startup]" line carries the milliseconds since main() began,
// so a slow boot shows exactly which step is responsible.
#pragma once

#include <chrono>
#include <cstdio>
#include <string>

namespace startuplog {

inline std::chrono::steady_clock::time_point origin() {
  static const auto start = std::chrono::steady_clock::now();
  return start;
}

// Call first thing in main() so the clock starts there.
inline void start() { (void)origin(); }

inline long long elapsedMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now() - origin()).count();
}

// The message text is unchanged from older releases; the timing is appended after it.
inline void mark(const char* what) {
  std::fprintf(stderr, "[startup] %s (+%lld ms)\n", what, elapsedMs());
  std::fflush(stderr);
}
inline void mark(const std::string& what) { mark(what.c_str()); }

}  // namespace startuplog
