#pragma once
// runProgram() of background.h for Linux
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <string>
#include <vector>

extern char **environ;

inline uint64_t tickMs() { return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }

// Waits for it to end and returns what it wrote. ok means that it reported success.
inline std::string runProgram(const std::string &program, const std::vector<std::string> &arguments, uint32_t timeoutMs, bool *ok = nullptr,
                              const std::atomic<bool> *cancel = nullptr) {
  if (ok) *ok = false;
  int ends[2];
  if (pipe2(ends, O_CLOEXEC)) return {};
  std::vector<char *> words{const_cast<char *>(program.c_str())};
  for (const std::string &a : arguments) words.push_back(const_cast<char *>(a.c_str()));
  words.push_back(nullptr);
  posix_spawn_file_actions_t files;
  posix_spawn_file_actions_init(&files);
  posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&files, ends[1], 1);
  pid_t child = 0;
  const bool started = !posix_spawn(&child, program.c_str(), &files, nullptr, words.data(), environ);
  posix_spawn_file_actions_destroy(&files);
  close(ends[1]);
  std::string out;
  if (started) {
    const uint64_t end = tickMs() + timeoutMs;
    int status = 0;
    bool stopped = false;
    for (bool open = true;;) {
      pollfd from{open ? ends[0] : -1, POLLIN, 0};
      if (poll(&from, 1, 5) > 0) {
        char part[4096];
        const ssize_t n = read(ends[0], part, sizeof part);
        if (n > 0) { if (out.size() < (4u << 20)) out.append(part, size_t(n)); continue; }
        open = n < 0;
      }
      if (!open && waitpid(child, &status, WNOHANG)) break;
      if (tickMs() < end && !(cancel && *cancel)) continue;
      stopped = true;
      kill(child, SIGKILL);
      while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
      break;
    }
    if (ok) *ok = !stopped && WIFEXITED(status) && !WEXITSTATUS(status);
  }
  close(ends[0]);
  return out;
}
