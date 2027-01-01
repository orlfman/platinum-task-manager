// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/stallreader_p.h"
#include "procdata.h"

namespace About
{
// The memory and the command of a process come from the kernel, but they can
// wait for a drive that the process itself waits for (#753). So Processes reads
// them on a thread of its own, with the same limits as an AppReader has.
class ProcessReader
{
public:
    using Wait = StallReader::Wait;

    explicit ProcessReader(ProcessPaths paths);

    struct Sample {
        QList<ProcessRow> rows;
        ProcessCollector::Changes changes;
    };
    struct Answer {
        bool stalled = true; // Or nobody waited for it any longer.
        std::optional<Sample> sample; // Without a stall: nothing if /proc can't be read.
    };
    ProcessCpuCapture captureCpu(std::optional<CpuTicks> system) const { return m_processes->captureCpu(system); }
    Answer sample(const Wait &wait, const ProcessCpuCapture &cpu, ProcessCollector::Sweep sweep,
                  ProcessCollector::CpuUpdate update);
    std::optional<OwnerCapture> ownerCapture(const Wait &wait); // Of the last sample.

    void close() { m_reader.close(); }
    StallReader &reader() { return m_reader; }

private:
    StallReader::Check check() const;

    const std::shared_ptr<ProcessCollector> m_processes;
    StallReader m_reader{"ptm-processes"};
};
}
