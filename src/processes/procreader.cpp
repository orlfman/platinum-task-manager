// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procreader.h"

namespace About
{
using Task = StallReader::Task;
using Sweep = ProcessCollector::Sweep;
using CpuUpdate = ProcessCollector::CpuUpdate;

ProcessReader::ProcessReader(ProcessPaths paths) : m_processes(std::make_shared<ProcessCollector>(std::move(paths))) {}

// After a stall: every process with its exact memory and its command, whatever
// was remembered.
StallReader::Check ProcessReader::check() const
{
    return {[processes = m_processes](const Task &task) {
        processes->forget();
        processes->sample({}, Sweep::Full, CpuUpdate::Seed, task.stop);
    }};
}

ProcessReader::Answer ProcessReader::sample(const Wait &wait, const ProcessCpuCapture &cpu, Sweep sweep, CpuUpdate update)
{
    auto answer = m_reader.ask<Answer>(wait, [processes = m_processes, cpu, sweep, update](const Task &task) {
        auto rows = processes->sample(cpu, sweep, update, task.stop);
        return Answer{false, rows ? std::optional(Sample{std::move(*rows), processes->changes()}) : std::nullopt};
    }, check());
    return answer ? std::move(*answer) : Answer();
}

std::optional<OwnerCapture> ProcessReader::ownerCapture(const Wait &wait)
{
    return m_reader.ask<std::optional<OwnerCapture>>(wait, [processes = m_processes](const Task &task) {
        return processes->ownerCapture(task.stop);
    }, check()).value_or(std::nullopt);
}
}
