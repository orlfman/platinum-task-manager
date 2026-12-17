// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privhelper.h"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace About::Priv;

namespace
{
int preflight()
{
    std::string_view line = "PTM-PREFLIGHT\n";
    while (!line.empty()) {
        const auto n = write(STDOUT_FILENO, line.data(), line.size());
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        line.remove_prefix(n);
    }
    return 4;
}

bool reload(int fd)
{
    const auto child = fork();
    if (child == 0) {
        if (dup2(STDERR_FILENO, STDOUT_FILENO) < 0 || signal(SIGPIPE, SIG_DFL) == SIG_ERR)
            _exit(127);
        char name[] = "udevadm", control[] = "control", option[] = "--reload";
        char *args[] = {name, control, option, nullptr};
        char *env[] = {nullptr};
        execveat(fd, "", args, env, AT_EMPTY_PATH);
        _exit(127);
    }
    return waitForReload(child, waitpid);
}
}

int main(int argc, char **argv)
{
    if (clearenv())
        return preflight();
    umask(0022);
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR || syscall(SYS_close_range, 3u, ~0u, 0)
        || geteuid() != 0 || argc < 5 || argc > int(maxZones + 5))
        return preflight();
    for (int i = 0; i <= 2; ++i)
        if (fcntl(i, F_GETFD) < 0)
            return preflight();
    std::array<std::string_view, maxZones + 4> args;
    for (int i = 1; i < argc; ++i)
        args[i - 1] = argv[i];
    const auto request = parseHelperArgs(std::span(args).first(argc - 1));
    if (!request)
        return preflight();
    const int root = open("/", O_DIRECTORY | O_RDONLY | O_CLOEXEC);
    if (root < 0)
        return preflight();
    Operations ops;
    ops.reload = reload;
    int lock = -1; // Kept, like root, until the process exits.
    return runHelper(ops, root, 0, 0, *request, lock);
}
