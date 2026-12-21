// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    const auto *setting = std::getenv("PTM_TEST_HELPER");
    const std::string_view mode = setting ? setting : "";
    if (mode == "exit" || mode == "error")
        return mode == "error";
    if (mode == "ignore")
        std::signal(SIGTERM, SIG_IGN);
    if (mode == "flood") {
        for (;;)
            std::puts("broken");
    }
    if (mode == "long") {
        for (;;)
            std::putchar('x');
    }
    if (mode == "silent")
        pause();
    if (mode == "bad")
        std::puts("bad\nbad\nbad");
    const bool xe = std::string_view(argv[0]).ends_with("xe_helper");
    for (unsigned long long n = 0;; ++n) {
        if (xe)
            std::puts(n ? "|Frequency|550|Render|35|Video|20" : "");
        else {
            std::printf("%llu|Frequency|0|Interrupts|0|Render|", n * 1000000000);
            if (mode == "half") {
                std::fflush(stdout);
                usleep(50000);
            }
            std::printf("%llu|Copy|0|Video|%llu|Enhance|0\n", n * 350000000, n * 200000000);
        }
        std::fflush(stdout);
        if (mode == "burst" && n < 2000)
            continue; // More than a pipe holds.
        if (n == 1 && mode == "stall")
            pause();
        if (mode == "fast")
            usleep(50000);
        else
            sleep(1);
    }
}
