// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "helper/privprotocol.h"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <sys/prctl.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{
bool isolate()
{
    if (prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) != 0 || geteuid() == 0)
        return false;
    std::ifstream status("/proc/self/status");
    unsigned fields = 0;
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("CapEff:") || line.starts_with("CapPrm:") || line.starts_with("CapAmb:")) {
            if (line.substr(7).find_first_not_of("0\t ") != std::string::npos)
                return false;
            ++fields;
        }
    }
    return fields == 3;
}
}

int main(int argc, char **argv)
{
    if (!isolate()) {
        std::cerr << "fake-pkexec isolation check failed\n";
        return 98;
    }
    if (argc < 3 || std::string_view(argv[1]) != "--disable-internal-agent") {
        std::cerr << "fake-pkexec missing --disable-internal-agent\n";
        return 97;
    }
    const std::string_view helper = argv[2];
    if (helper.empty() || helper.find("/usr/local/libexec/") != std::string_view::npos
        || helper.find("/usr/libexec/") != std::string_view::npos) {
        std::cerr << "fake-pkexec refused production helper path\n";
        return 96;
    }
    std::vector<std::string_view> helperArgs;
    helperArgs.reserve(static_cast<size_t>(argc - 3));
    for (int i = 3; i < argc; ++i)
        helperArgs.emplace_back(argv[i]);

    // Round-trip every GUI-emitted vector through the real pure parser (#329).
    const auto parsed = About::Priv::parseHelperArgs(helperArgs);
    if (!parsed) {
        std::cerr << "fake-pkexec parseHelperArgs rejected argv\n";
        return 99;
    }
    const auto rebuilt = About::Priv::buildHelperArgs(*parsed);
    if (rebuilt.size() != helperArgs.size()) {
        std::cerr << "fake-pkexec round-trip size mismatch\n";
        return 95;
    }
    for (size_t i = 0; i < rebuilt.size(); ++i) {
        if (rebuilt[i] != helperArgs[i]) {
            std::cerr << "fake-pkexec round-trip mismatch at " << i << "\n";
            return 94;
        }
    }

    if (const char *logPath = std::getenv("PTM_FAKE_PKEXEC_LOG"); logPath && *logPath) {
        std::ofstream out(logPath, std::ios::app);
        for (int i = 1; i < argc; ++i)
            out << argv[i] << (i + 1 < argc ? '\t' : '\n');
    }
    if (const char *readyPath = std::getenv("PTM_FAKE_PKEXEC_READY"); readyPath && *readyPath) {
        std::ofstream out(readyPath);
        out << parsed->nonce << '\n';
    }
    if (const char *waitPath = std::getenv("PTM_FAKE_PKEXEC_WAIT"); waitPath && *waitPath) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (access(waitPath, F_OK) != 0 && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    struct DoneMarker {
        const char *path = std::getenv("PTM_FAKE_PKEXEC_DONE_FILE");
        ~DoneMarker()
        {
            if (path && *path) {
                std::ofstream out(path);
                out << "done\n";
            }
        }
    } doneMarker;

    const std::string_view mode = std::getenv("PTM_FAKE_PKEXEC_MODE") ? std::getenv("PTM_FAKE_PKEXEC_MODE") : "status0";
    const auto &nonce = parsed->nonce;
    if (mode == "dismissed")
        return 126;
    if (mode == "not-authorized")
        return 127;
    if (mode == "preflight") {
        std::cout << "PTM-PREFLIGHT\n" << std::flush;
        return 4;
    }
    if (mode == "status0") {
        std::cout << "PTM-START " << nonce << "\nPTM-RESULT " << nonce << " 0\n" << std::flush;
        return 0;
    }
    if (mode == "status0-with-stderr") {
        std::cerr << std::string(1024, 'd') << std::flush;
        std::cout << "PTM-START " << nonce << "\nPTM-RESULT " << nonce << " 0\n" << std::flush;
        return 0;
    }
    if (mode == "status4") {
        std::cout << "PTM-START " << nonce << "\nPTM-RESULT " << nonce << " 4\n" << std::flush;
        return 4;
    }
    if (mode == "status6") {
        std::cout << "PTM-START " << nonce << "\nPTM-RESULT " << nonce << " 6\n" << std::flush;
        return 6;
    }
    if (mode == "uncertain-no-markers")
        return 0;
    if (mode == "uncertain-wrong-nonce") {
        const std::string other(32, nonce[0] == 'a' ? 'b' : 'a');
        std::cout << "PTM-START " << nonce << "\nPTM-RESULT " << other << " 0\n" << std::flush;
        return 0;
    }
    if (mode == "uncertain-mismatch-code") {
        std::cout << "PTM-START " << nonce << "\nPTM-RESULT " << nonce << " 0\n" << std::flush;
        return 4;
    }
    if (mode == "uncertain-extra-line") {
        std::cout << "PTM-START " << nonce << "\nextra\nPTM-RESULT " << nonce << " 0\n" << std::flush;
        return 0;
    }
    if (mode == "uncertain-crash") {
        std::cout << "PTM-START " << nonce << "\n" << std::flush;
        std::raise(SIGTERM);
        return 1;
    }
    if (mode == "uncertain-stdout-overflow") {
        std::cout << "PTM-START " << nonce << "\n" << std::string(2048, 'x') << "\nPTM-RESULT " << nonce << " 0\n" << std::flush;
        return 0;
    }
    if (mode == "uncertain-stderr-overflow") {
        std::cerr << std::string(About::Priv::stderrLimit + 128, 'e') << std::flush;
        std::cout << "PTM-START " << nonce << "\nPTM-RESULT " << nonce << " 0\n" << std::flush;
        return 0;
    }
    return 93;
}
