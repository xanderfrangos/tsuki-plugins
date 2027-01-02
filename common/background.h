#pragma once
// Runs Tsuki's program out of sight, on a thread of ours, so the stream never
// waits. Saves plugin settings the way Tsuki's plugin page does.
#ifdef _WIN32
#include <windows.h>
#else
#include "file_settings.h"
#include "process_linux.h"
#endif
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include "json.h"
#include "look.h"

#ifdef _WIN32
inline uint64_t tickMs() { return GetTickCount64(); }

// Waits for it to end and returns what it wrote. ok means that it reported success.
inline std::string runProgram(const std::wstring &program, const std::vector<std::string> &arguments, DWORD timeoutMs, bool *ok = nullptr,
                              const std::atomic<bool> *cancel = nullptr) {
  std::wstring line = L"\"" + program + L"\"";
  for (const std::string &a : arguments) { // Windows' rules for quotes
    line += L" \"";
    size_t slashes = 0;
    for (const wchar_t c : wide(a)) {
      if (c == L'\\') { ++slashes; line += c; continue; }
      if (c == L'"') line.append(slashes + 1, L'\\');
      slashes = 0;
      line += c;
    }
    line.append(slashes, L'\\');
    line += L"\"";
  }
  if (ok) *ok = false;
  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  HANDLE from = nullptr, to = nullptr;
  if (!CreatePipe(&from, &to, &inherit, 1 << 16)) return {};
  SetHandleInformation(from, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOEXW start{};
  start.StartupInfo.cb = sizeof(start);
  start.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  start.StartupInfo.hStdOutput = to;
  // Only this handle is inherited, not whatever else the stream has open.
  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<char> list(size);
  start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(list.data());
  PROCESS_INFORMATION p{};
  std::string out;
  const bool ready = InitializeProcThreadAttributeList(start.lpAttributeList, 1, 0, &size) &&
                     UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &to, sizeof(to), nullptr, nullptr);
  const bool started = ready && CreateProcessW(program.c_str(), &line[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &start.StartupInfo, &p);
  CloseHandle(to);
  if (started) {
    const uint64_t end = tickMs() + timeoutMs;
    for (bool running = true;;) {
      DWORD waiting = 0, n = 0;
      char part[4096];
      if (PeekNamedPipe(from, nullptr, 0, nullptr, &waiting, nullptr) && waiting) {
        if (ReadFile(from, part, sizeof(part), &n, nullptr) && out.size() < (4u << 20)) out.append(part, n);
        continue;
      }
      if (!running) break;
      running = WaitForSingleObject(p.hProcess, 5) != WAIT_OBJECT_0;
      if (running && (tickMs() > end || (cancel && *cancel))) { TerminateProcess(p.hProcess, 1); break; }
    }
    DWORD code = 1;
    if (ok) *ok = GetExitCodeProcess(p.hProcess, &code) && code == 0;
    CloseHandle(p.hThread); CloseHandle(p.hProcess);
  }
  if (ready) DeleteProcThreadAttributeList(start.lpAttributeList);
  CloseHandle(from);
  return out;
}
#endif

inline FilePath tsukiProgram() {
#ifdef _WIN32
  return programFolder() + L"tsuki.exe";
#else
  return programFolder() + "tsuki";
#endif
}

class Background {
public:
  explicit Background(FilePath program = tsukiProgram()) : program(std::move(program)) {}
  ~Background() { finish(); }
  // Later changes to the same setting replace earlier ones that weren't saved yet. Ones that
  // could not be saved get another chance together with the next of that page.
  void save(const std::string &page, const std::string &key, const std::string &value) {
    { std::lock_guard<std::mutex> hold(lock); changes[page][key] = value; changes[page].insert(missed[page].begin(), missed[page].end()); missed.erase(page); saveAt = tickMs() + 400; }
    start();
  }
  void run(std::function<void(const FilePath &program)> task) {
    { std::lock_guard<std::mutex> hold(lock); tasks.push_back(std::move(task)); }
    start();
  }
  // Does what is left, and saves without waiting for more changes.
  void finish() {
    { std::lock_guard<std::mutex> hold(lock); stopping = true; }
    wake.notify_one();
    if (worker.joinable()) worker.join();
    stopping = false;
  }

  std::atomic<bool> stopping{false}; // for a task that nobody needs any more
  std::function<void(const std::string &page)> failed; // on the thread, when that could not be saved. Set it before the first change

private:
  using Changes = std::map<std::string, std::map<std::string, std::string>>;
  const FilePath program;
  std::mutex lock;
  std::condition_variable wake;
  std::thread worker;
  std::deque<std::function<void(const FilePath &)>> tasks;
  Changes changes, missed;
  uint64_t saveAt = 0;

  void start() {
    if (!worker.joinable()) worker = std::thread([this] { work(); });
    wake.notify_one();
  }
  void work() {
    std::unique_lock<std::mutex> hold(lock);
    for (;;) {
      if (!tasks.empty()) {
        const auto task = std::move(tasks.front());
        tasks.pop_front();
        hold.unlock(); task(program); hold.lock();
      } else if (!changes.empty() && (stopping || tickMs() >= saveAt)) {
        const Changes now = std::move(changes);
        changes.clear();
        hold.unlock();
        for (const auto &page : now) {
          if (store(page)) continue;
          { // with a change that came meanwhile, or the next one. Newer values stay
            std::lock_guard<std::mutex> again(lock);
            (changes.count(page.first) ? changes : missed)[page.first].insert(page.second.begin(), page.second.end());
          }
          if (failed) failed(page.first);
        }
        hold.lock();
      } else if (stopping) return;
      else if (changes.empty()) wake.wait(hold);
      else wake.wait_for(hold, std::chrono::milliseconds(50));
    }
  }
  static Json last(const std::string &out) { // the answer is the last line
    const size_t end = out.find_last_not_of("\r\n");
    if (end == std::string::npos) return {};
    const size_t before = out.find_last_of('\n', end), from = before == std::string::npos ? 0 : before + 1;
    return Json::parse(out.substr(from, end + 1 - from));
  }
  bool store(const Changes::value_type &page) {
    for (int attempt = 0; attempt < 3; ++attempt) { // the plugin page can save at the same time
      const Json state = last(runProgram(program, {"plugins", "manage", "state"}, 10000));
      const Json *found = nullptr;
      const Json &pages = state["state"]["settings"]["pages"];
      for (auto &p : pages.members) if (p.second["id"].text == page.first) found = &p.second;
#ifndef _WIN32
      // Ours that take the place of a part of Tsuki have no page there
      if (!found && state && !sharedFolder().empty() && saveFileSettings(page.first, page.second)) return true;
#endif
      if (!found) { std::fprintf(stderr, "[settings] %s can't be saved now\n", page.first.c_str()); return false; }
      // Saving replaces all of a page's changed settings, so keep the others.
      std::map<std::string, std::string> values = page.second;
      for (auto &o : (*found)["overridden"].members) values.emplace(o.second.text, (*found)["config"][o.second.text.c_str()].text);
      std::string body;
      for (auto &v : values) {
        const Json *setting = nullptr;
        for (auto &s : (*found)["settings"].members) if (s.second["key"].text == v.first) setting = &s.second;
        if (!setting || (*setting)["default"].text == v.second) continue; // back to the default
        body += (body.empty() ? "" : ",") + Json::quote(v.first) + ":" + ((*setting)["kind"].text == "choice" ? Json::quote(v.second) : v.second);
      }
      if (last(runProgram(program, {"plugins", "manage", "save-settings", page.first, (*found)["revision"].text, "{" + body + "}"}, 10000))["ok"].on()) return true;
    }
    std::fprintf(stderr, "[settings] %s could not be saved\n", page.first.c_str());
    return false;
  }
};
