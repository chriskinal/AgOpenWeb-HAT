// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "proc.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstring>

extern char** environ;

namespace aow::proc {

int run(const std::vector<std::string>& args, std::string* out, int timeoutS) {
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) return -1;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 2);
    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    // nmcli's messages in English, whatever the unit's locale: they are shown on the page.
    std::vector<char*> env;
    for (char** e = environ; *e; ++e)
        if (std::strncmp(*e, "LC_ALL=", 7) && std::strncmp(*e, "LANG=", 5)) env.push_back(*e);
    static char lcAll[] = "LC_ALL=C";
    env.push_back(lcAll);
    env.push_back(nullptr);
    pid_t pid = -1;
    const int rc = posix_spawnp(&pid, argv[0], &fa, nullptr, argv.data(), env.data());
    posix_spawn_file_actions_destroy(&fa);
    close(fds[1]);
    if (rc != 0) {
        close(fds[0]);
        return -1;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutS);
    bool timedOut = false;
    char buf[1024];
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) { timedOut = true; break; }
        pollfd p{fds[0], POLLIN, 0};
        if (poll(&p, 1, static_cast<int>(left)) <= 0) continue;
        const ssize_t n = read(fds[0], buf, sizeof buf);
        if (n <= 0) break;
        if (out) out->append(buf, static_cast<size_t>(n));
    }
    close(fds[0]);
    if (timedOut) kill(pid, SIGKILL);
    int status = 0;
    if (waitpid(pid, &status, 0) != pid || timedOut) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

std::string message(std::string s) {
    // The last line that says something: nmcli ends a failed activation with a "Hint: use
    // journalctl ..." line after the reason.
    for (;;) {
        while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back();
        const size_t nl = s.rfind('\n');
        const std::string last = nl == std::string::npos ? s : s.substr(nl + 1);
        if (last.rfind("Hint: ", 0) != 0 || nl == std::string::npos) {
            s = last;
            break;
        }
        s.resize(nl);
    }
    if (s.rfind("Error: ", 0) == 0) s = s.substr(7);
    return s.empty() ? "no reason given" : s;
}

}  // namespace aow::proc
