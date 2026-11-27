#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(__unix__) && !defined(__APPLE__)
#include <unistd.h>
extern char** environ;
#endif

namespace {

#if defined(__unix__) && !defined(__APPLE__)
bool IsManagedEnvPrefix(const char* name) {
  return std::strncmp(name, "GLIDE_NG_", 9) == 0 ||
         std::strncmp(name, "FX_", 3) == 0 ||
         std::strncmp(name, "SST", 3) == 0 ||
         std::strncmp(name, "SDL_", 4) == 0;
}
#endif

// Snapshots and restores all wrapper, 3dfx, and SDL environment variables
// around every Catch2 test-case execution pass so single-process test runs
// remain isolated regardless of test ordering or early REQUIRE failures.
class EnvIsolationListener final : public Catch::EventListenerBase {
 public:
  using Catch::EventListenerBase::EventListenerBase;

  void testCasePartialStarting(Catch::TestCaseInfo const&, uint64_t) override {
#if defined(__unix__) && !defined(__APPLE__)
    m_savedEnv.clear();
    if (!environ) return;
    for (char** entry = environ; *entry != nullptr; ++entry) {
      const char* eq = std::strchr(*entry, '=');
      if (!eq || eq == *entry) continue;
      std::string key(*entry, static_cast<size_t>(eq - *entry));
      if (IsManagedEnvPrefix(key.c_str())) {
        m_savedEnv.emplace(std::move(key), std::string(eq + 1));
      }
    }
#endif
  }

  void testCasePartialEnded(Catch::TestCaseStats const&, uint64_t) override {
#if defined(__unix__) && !defined(__APPLE__)
    // Collect keys first; never mutate environ while iterating it.
    std::vector<std::string> currentKeys;
    if (environ) {
      for (char** entry = environ; *entry != nullptr; ++entry) {
        const char* eq = std::strchr(*entry, '=');
        if (!eq || eq == *entry) continue;
        std::string key(*entry, static_cast<size_t>(eq - *entry));
        if (IsManagedEnvPrefix(key.c_str())) {
          currentKeys.push_back(std::move(key));
        }
      }
    }

    for (const std::string& key : currentKeys) {
      if (m_savedEnv.find(key) == m_savedEnv.end()) {
        ::unsetenv(key.c_str());
      }
    }
    for (const auto& kv : m_savedEnv) {
      ::setenv(kv.first.c_str(), kv.second.c_str(), 1);
    }
#endif
  }

 private:
  std::unordered_map<std::string, std::string> m_savedEnv;
};

}  // namespace

CATCH_REGISTER_LISTENER(EnvIsolationListener)
