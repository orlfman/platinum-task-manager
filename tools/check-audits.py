#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Platinum's audit, performance, changelog and status archives. Requires the local Git history."""

import argparse
from collections import Counter
from datetime import date, datetime
from hashlib import sha256
from pathlib import Path
import posixpath
import re
import subprocess
import sys
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1]
BASE = "6946097330beccecf6654d69b63796436f9b9a7d"
DIGEST = "27d4fd2eb5b8b831a8ab37fcd18bb9ef8b66d4bb596adc454b2929f01fd57f04"
PERF_BASE = "c181e01e1a51fe8074e63a6cd05157433b219bad"
PERF_DIGEST = "c490d7c2569e39b6f984ef44a418f28636cba54dc8200f36347ff849fe298538"
LOG_BASE = "ae3e583bc0ad3a02b2092b92b991e54af8d012ad"
LOG_DIGEST = "88b49468d060988dac569b779df84a9e683f67052e56bec0f84d2ba742a1d55b"
ZONE = ZoneInfo("America/Phoenix")
ARCHIVE = "docs/audits/"
PERF_ARCHIVE = "docs/performance/"
PERF_FRONT = "docs/PERFORMANCE.md"
LOG_ARCHIVE = "docs/changelog/"
LOG_FRONT = "CHANGELOG.md"
PLAN = "PLAN.md"
# The status notes PLAN.md had until 2026-12-25. Nothing is added to them.
# Removing private material needs the user's OK and a new digest.
STATUS = "docs/STATUS-HISTORY.md"
STATUS_DIGEST = "b075a07ec00ac9e66b9094f7f4b080aa4ec46e916e6481f9630d9537c43b31cd"
# PLAN.md holds one status note, which is replaced. This keeps it short. A note
# starts a line with "**Title, YYYY-MM-DD (Agent, Model).**", which may wrap.
STATUS_LINES = 20
NOTE = re.compile(r"^\*\*(?:(?:(?!\*\*)[\s\S])*?,\s)?\d{4}-\d{2}-\d{2}\s?[(;.,:]", re.M)
INDEX = ARCHIVE + "INDEX.md"
MANIFEST = ARCHIVE + "MANIFEST.tsv"
LEGACY = ARCHIVE + "legacy-status.md"
TRACE = "docs/FINDING-RECONCILIATION-2026-12-23.md"
REGISTER = "AUDIT.md"
FILES = [REGISTER, ARCHIVE, PERF_ARCHIVE, TRACE, "AGENTS.md", PERF_FRONT,
         LOG_ARCHIVE, LOG_FRONT, PLAN, STATUS]
ACTIVE = ("Open", "Plan recheck", "Code recheck", "User decision", "Needs reconciliation")
CLOSED = ("Verified in code", "Verified in plan", "Accepted", "Deferred", "Not an issue")
PRIORITIES = ("P1", "P2", "P3")
DAY = re.compile(r"docs/audits/(\d{4}/\d{2}/\d{2})\.md")
PERF_DAY = re.compile(r"docs/performance/(\d{4}/\d{2}/\d{2})\.md")
LOG_DAY = re.compile(r"docs/changelog/(\d{4}/\d{2}/\d{2})\.md")
HEADING = re.compile(r"## (\d{4}-\d{2}-\d{2}), (.+) — (.+)")
LINK = re.compile(r"\[([^\]\n]+)\]\(([^)\s]+)\)")
HOME_PATH_SUB = re.compile(rb"/home/[^/\s`\"'<>)]+/")
HOME_PATH_ANY = re.compile(rb"/home/[^/\s`\"'<>)]+")
EXCEPTIONS = {
    576: "AGENTS.md#layout",
    10941: "docs/PERFORMANCE.md#2026-12-09-codex-gpt-6--processes-cgroup-ownership-watches-168172",
    13880: "docs/PERFORMANCE.md",
    14582: "docs/PERFORMANCE.md",
}
# These plans moved to docs/plans/ on 2026-12-24. Reports and the trace can't be
# edited, so their 28 older links are looked up there. The numbers are the last
# line with such a link. Links after it have to use the new path.
MOVED = {f"docs/PLAN-{name}.md": f"docs/plans/PLAN-{name}.md" for name in (
    "AMD-CPU-POWER", "APP-CONTROL", "HIDDEN-APP-MEMORY", "PREFERENCES",
    "TEMPERATURE-COLOURS", "WORKAROUNDS")}
MOVED_UNTIL = {TRACE: 164, ARCHIVE + "2026/12/23.md": 1659, ARCHIVE + "2026/12/24.md": 756}
# docs/PERFORMANCE.md split into docs/performance/YYYY/MM/DD.md on 2026-12-24.
# Three internal links and 17 home paths (user decision, 2026-12-24) are fixed
# in the imported baseline bytes; everything else matches PERF_BASE verbatim.
PERF_LINK_FIXES = {
    PERF_ARCHIVE + "2026/12/05.md": (
        b"[#125](#2026-12-06-codex-gpt-6--memory-snapshot-storage-125)",
        b"[#125](06.md#2026-12-06-codex-gpt-6--memory-snapshot-storage-125)",
    ),
    PERF_ARCHIVE + "2026/12/19.md": (
        b"[verification plan](plans/PLAN-DEFAULT-UPDATE-INTERVAL.md#verification-before-shipping)",
        b"[verification plan](../../../plans/PLAN-DEFAULT-UPDATE-INTERVAL.md#verification-before-shipping)",
    ),
    PERF_ARCHIVE + "2026/12/23.md": (
        b"[the audit log](../AUDIT.md)",
        b"[the audit log](../../../../AUDIT.md)",
    ),
}
PERF_HOME_COUNTS = {
    PERF_ARCHIVE + "2026/12/07.md": 4,
    PERF_ARCHIVE + "2026/12/08.md": 6,
    PERF_ARCHIVE + "2026/12/13.md": 2,
    PERF_ARCHIVE + "2026/12/21.md": 4,
    PERF_ARCHIVE + "2026/12/22.md": 1,
}
# User-approved redactions for committed performance entries, added in order per
# daily file as (compiled_bytes_regex, replacement_bytes, exact_count).
PERF_REDACTIONS = {}
# The same for committed changelog entries.
LOG_REDACTIONS = {}
# Newest sessions listed in CHANGELOG.md.
LOG_RECENT = 10
# Last line in each immutable daily audit file with a pre-split anchored link to
# docs/PERFORMANCE.md#YYYY-MM-DD-... (counted from line 1 of the full file).
PERF_MOVED_UNTIL = {
    ARCHIVE + "2026/12/23.md": 1702,
    ARCHIVE + "2026/12/24.md": 909,
}


def require(ok, why):
    if not ok:
        raise ValueError(why)


def git(*args, data=None):
    return subprocess.run(["git", *args], cwd=ROOT, input=data,
                          stdout=subprocess.PIPE, check=True).stdout


def snapshot(rev, names=FILES):
    """Read a worktree, Git index (:) or revision without checking anything out."""
    if rev is None:
        paths = []
        for name in names:
            if name.endswith("/"):
                folder = ROOT / name
                require(not folder.is_symlink(), f"unexpected symlink {folder}")
                if folder.exists():
                    paths.extend(folder.rglob("*"))
            else:
                paths.append(ROOT / name)
        result = {}
        for path in paths:
            require(not path.is_symlink(), f"unexpected symlink {path}")
            if path.is_file() and path.resolve().is_relative_to(ROOT):
                result[path.relative_to(ROOT).as_posix()] = path.read_bytes()
        return result

    staged = rev == ":"
    cmd = ["ls-files", "-s"] if staged else ["ls-tree", "-r", rev]
    paths, oids = [], []
    for entry in git("--literal-pathspecs", *cmd, "-z", "--", *names).split(b"\0"):
        if not entry:
            continue
        meta, path = entry.split(b"\t", 1)
        mode, second, third = meta.split()
        require(mode in (b"100644", b"100755") and (not staged or third == b"0"), f"bad mode or conflict {path}")
        paths.append(path.decode())
        oids.append(second if staged else third)
    raw = git("cat-file", "--batch", data=b"".join(oid + b"\n" for oid in oids))
    result = {}
    offset = 0
    for path in paths:
        end = raw.index(b"\n", offset)
        length = int(raw[offset:end].split()[2])
        result[path] = raw[end + 1:end + 1 + length]
        offset = end + length + 2
    return result


def split(original):
    """Derive every boundary from the Git blob, never from the proposed manifest."""
    require(sha256(original).hexdigest() == DIGEST, "incorrect Git baseline")
    parts = {LEGACY: bytearray()}
    current = LEGACY
    for line in original.splitlines(keepends=True):
        if line.startswith(b"## 20"):
            stamp = date.fromisoformat(line[3:13].decode())
            path = ARCHIVE + stamp.strftime("%Y/%m/%d.md")
            require(current == LEGACY or path >= current, "baseline dates reversed")
            current = path
        parts.setdefault(current, bytearray()).extend(line)
    return {path: bytes(part) for path, part in parts.items()}


def manifest(parts):
    rows = [f"# {BASE} AUDIT.md {DIGEST}",
            "path\toffset\tbytes\tsha256\tfirst_line\tlast_line\treports"]
    offset, first = 0, 1
    for path, part in parts.items():
        last = first + part.count(b"\n") - 1
        count = len(re.findall(rb"^## 20", part, re.M))
        rows.append(f"{path[len(ARCHIVE):]}\t{offset}\t{len(part)}\t{sha256(part).hexdigest()}"
                    f"\t{first}\t{last}\t{count}")
        offset += len(part)
        first = last + 1
    return ("\n".join(rows) + "\n").encode()


def slug(text):
    # GitHub heading fragments for this archive's plain text and inline code.
    return re.sub(r"[^\w -]", "", text.lower()).replace(" ", "-")


def headings(lines):
    used = set()
    for n, line in enumerate(lines, 1):
        title = re.fullmatch(r"#{1,6} (.+)", line)
        if title:
            base = slug(title[1].strip())
            anchor, suffix = base, 0
            while anchor in used:
                suffix += 1
                anchor = f"{base}-{suffix}"
            used.add(anchor)
            yield n, anchor


def split_performance(original):
    """Derive expected post-split daily prefixes from the pre-split performance blob."""
    require(sha256(original).hexdigest() == PERF_DIGEST, "incorrect performance Git baseline")
    parts = {}
    current = None
    for line in original.splitlines(keepends=True):
        if line.startswith(b"## 20"):
            stamp = date.fromisoformat(line[3:13].decode())
            path = PERF_ARCHIVE + stamp.strftime("%Y/%m/%d.md")
            require(current is None or path >= current, "performance baseline dates reversed")
            current = path
        if current is not None:
            parts.setdefault(current, bytearray()).extend(line)
    result = {}
    for path, buf in parts.items():
        data = bytes(buf)
        if path in PERF_LINK_FIXES:
            old, new = PERF_LINK_FIXES[path]
            require(data.count(old) == 1, f"expected 1 link fix in {path}")
            data = data.replace(old, new, 1)
        data, count = HOME_PATH_SUB.subn(b"~/", data)
        require(count == PERF_HOME_COUNTS.get(path, 0),
                f"unexpected home path count in {path}: {count}")
        result[path] = data
    return result


def split_changelog(original):
    """Derive the daily files from the unsplit changelog.

    It was newest first. Daily files are oldest first, like the other archives,
    so that new entries can only be appended. Relative links get the path from
    the daily folder. Nothing else changes.
    """
    require(sha256(original).hexdigest() == LOG_DIGEST, "incorrect changelog Git baseline")
    opening, *entries = re.split(r"(?m)^(?=## 20)", original.decode())
    require(opening == "# Changelog\n\n", "unexpected changelog opening")
    parts, newest = {}, None
    for entry in entries:
        stamp = date.fromisoformat(entry[3:13])
        require(newest is None or stamp <= newest, "changelog baseline dates reversed")
        newest = stamp
        entry = LINK.sub(
            lambda m: m[0] if m[2].startswith(("http://", "https://")) else f"[{m[1]}](../../../../{m[2]})",
            entry)
        parts.setdefault(LOG_ARCHIVE + stamp.strftime("%Y/%m/%d.md"), []).append(entry.rstrip("\n") + "\n")
    return {path: "\n".join(reversed(day)).encode() for path, day in sorted(parts.items())}


def days(files, pattern=DAY):
    return {path: blob for path, blob in files.items() if pattern.fullmatch(path)}


def has_perf(files):
    return any(path.startswith(PERF_ARCHIVE) for path in files)


def has_log(files):
    return any(path.startswith(LOG_ARCHIVE) for path in files)


def redaction_chain(blob, rules, prefix_only=False):
    """Return [blob, after_rule_1, ...] for each listed redaction that matches.

    For whole-file checks (`prefix_only=False`), each matching rule must match
    its exact declared count. For imported baseline prefix checks
    (`prefix_only=True`), a rule spanning both the imported part and later
    appended text of the same day may match fewer than `count` times in the
    prefix (never more); the whole-file check still enforces the exact total.
    """
    chain = [blob]
    cur = blob
    for pattern, repl, count in rules:
        nxt, found = pattern.subn(repl, cur)
        if found:
            ok = found <= count if prefix_only else found == count
            require(ok, f"redaction count mismatch: expected {count}, found {found}")
            require(nxt != cur, "no-op redaction")
            chain.append(nxt)
            cur = nxt
    return chain


def check_daily_appends(current_days, old_days, today, pattern, label, redactions=None):
    """Enforce append-only history, floor/future date bounds, and complete new entries."""
    floor = max(old_days)
    redactions = redactions or {}
    for path, blob in old_days.items():
        require(path in current_days, f"committed bytes lost in {path}")
        actual = current_days[path]
        expected = blob
        if not actual.startswith(expected):
            rules = redactions.get(path, ())
            chain = redaction_chain(expected, rules)
            matched = [candidate for candidate in chain[1:] if actual.startswith(candidate)]
            require(matched, f"committed bytes lost in {path}")
            expected = matched[-1]
            if path < floor:
                require(actual == expected, f"older day changed {path}")
            continue
        require(path >= floor or actual == expected, f"older day changed {path}")
    for path, blob in sorted(current_days.items()):
        stamp = date.fromisoformat(pattern.fullmatch(path)[1].replace("/", "-"))
        require(stamp <= today, f"future {label} {path}")
        before = old_days.get(path, b"")
        if path in old_days:
            if blob == before:
                continue
            if not blob.startswith(before):
                chain = redaction_chain(before, redactions.get(path, ()))
                matched = [candidate for candidate in chain[1:] if blob.startswith(candidate)]
                require(matched, f"committed bytes lost in {path}")
                before = matched[-1]
                if blob == before:
                    continue
        require(path >= floor, f"backdated {label} {path}")
        extra = blob[len(before):].decode()
        require(extra.endswith("\n") and extra.lstrip("\n").startswith("## "),
                f"expected complete appended {label}s in {path}")
        for block in re.split(r"(?m)(?=^## )", extra.lstrip("\n")):
            if not block:
                continue
            title, _, body = block.partition("\n")
            match = HEADING.fullmatch(title)
            require(match and match[1] == stamp.isoformat() and body.strip(),
                    f"invalid or out-of-order {label} {title!r} in {path}")


def check_history(files, previous, today, parts):
    require(files[MANIFEST] == manifest(parts), "manifest differs from Git baseline")
    require(files[LEGACY] == parts[LEGACY], "legacy opening changed")
    require(parts.keys() <= files.keys(), f"missing imported files {parts.keys() - files.keys()}")
    reconstructed = b"".join(files[path][:len(part)] for path, part in parts.items())
    require(reconstructed == b"".join(parts.values()), "imported bytes changed or truncated")
    unknown = [p for p in files if p.startswith(ARCHIVE)
               and p not in (MANIFEST, INDEX, LEGACY) and not DAY.fullmatch(p)]
    require(not unknown, f"unexpected archive files {unknown}")
    old = days(previous)
    if not old:
        require(previous[REGISTER] == reconstructed and MANIFEST not in previous,
                "missing parent archive or incorrect unsplit parent")
        old = days(parts)
    check_daily_appends(days(files), old, today, DAY, "report")


def check_log_history(files, previous, today, parts, archive, pattern, front, digest, redactions, name):
    """Protect the imported and committed entries of the performance log or the changelog."""
    unknown = [p for p in files if p.startswith(archive) and not pattern.fullmatch(p)]
    require(not unknown, f"unexpected {name} archive files {unknown}")
    current = days(files, pattern)
    old = days(previous, pattern)
    require(bool(current), f"{name} archive deleted")
    require(parts.keys() <= current.keys(),
            f"missing imported {name} files {parts.keys() - current.keys()}")
    for path, base_part in parts.items():
        chain = redaction_chain(base_part, redactions.get(path, ()), prefix_only=True)
        actual_matches = [idx for idx, pref in enumerate(chain) if current[path].startswith(pref)]
        require(actual_matches, f"imported {name} bytes changed or truncated in {path}")
        if path in old:
            prev_matches = [idx for idx, pref in enumerate(chain) if old[path].startswith(pref)]
            if prev_matches:
                require(max(actual_matches) >= max(prev_matches),
                        f"redaction reverted in {path}")
    if not old:
        require(front in previous and sha256(previous[front]).hexdigest() == digest,
                f"missing parent {name} log or incorrect unsplit parent")
        old = parts
    check_daily_appends(current, old, today, pattern, "entry", redactions)
    require(front in files, f"missing {front}")
    require(not re.search(rb"(?m)^## 20", files[front]), f"dated entry added to {front}")
    for path, blob in sorted(current.items()):
        require(not HOME_PATH_ANY.search(blob), f"home path in {path}")


def check_performance_history(files, previous, today, perf_parts):
    check_log_history(files, previous, today, perf_parts, PERF_ARCHIVE, PERF_DAY,
                      PERF_FRONT, PERF_DIGEST, PERF_REDACTIONS, "performance")


def check_changelog(files, previous, today, log_parts):
    """Check the changelog's daily files and that CHANGELOG.md is up to date with them."""
    check_log_history(files, previous, today, log_parts, LOG_ARCHIVE, LOG_DAY,
                      LOG_FRONT, LOG_DIGEST, LOG_REDACTIONS, "changelog")
    catalog = reports(files, LOG_DAY, require_unique_h2=True)
    require(not HOME_PATH_ANY.search(files[LOG_FRONT]), f"home path in {LOG_FRONT}")
    register = files[LOG_FRONT].decode()
    newest = next(reversed(catalog))
    tick = re.findall(r"^Last updated (\S+)$", register, re.M)
    require(len(tick) == 1 and date.fromisoformat(tick[0]) <= today
            and tick[0] >= newest.split("#")[0][-13:-3].replace("/", "-"), "wrong changelog date")
    for cell, left in table(register, "Unfinished work", 2):
        link = LINK.fullmatch(cell)
        require(link and link[2] in catalog and left, f"bad unfinished work row {cell}")
    recent = table(register, "Recent sessions", 2)
    expected = list(reversed(catalog))[:LOG_RECENT]
    require(len(recent) == len(expected), f"expected {len(expected)} recent sessions")
    for (cell, outcome), dest in zip(recent, expected):
        link = LINK.fullmatch(cell)
        heading, _, lines = catalog[dest]
        title = HEADING.fullmatch(lines[heading-1])
        require(link and outcome and link[2] == dest and link[1] == f"{title[1]} · {title[3]}",
                f"stale recent session, expected {dest}")
    calendar = table(register, "Days", 3)
    require(all(row[2] for row in calendar), "day without a summary")
    counts = Counter(key.split("#")[0] for key in catalog)
    expected = [[f"[{p[-13:-3].replace('/', '-')}]({p})", str(counts[p])] for p in reversed(counts)]
    require([row[:2] for row in calendar] == expected, "stale changelog days")
    return len(catalog)


def check_plan(files):
    """Keep the old status notes as they are and PLAN.md free of new old ones."""
    require(STATUS in files, f"missing {STATUS}")
    require(sha256(files[STATUS]).hexdigest() == STATUS_DIGEST, f"{STATUS} changed")
    require(PLAN in files, f"missing {PLAN}")
    text = files[PLAN].decode()
    require(not HOME_PATH_ANY.search(files[PLAN]), f"home path in {PLAN}")
    parts = re.split(r"(?m)^## Status\n", text)
    require(len(parts) == 2, f"missing or duplicate Status section in {PLAN}")
    section = re.split(r"(?m)^## ", parts[1])[0]
    require(section.count("### Claims\n") == 1, f"missing or duplicate Claims in {PLAN}")
    note, claims = section.split("### Claims\n")
    note = note.strip("\n")
    require(NOTE.match(note) and len(NOTE.findall(text)) == 1 and "\n#" not in note
            and note.count("\n") < STATUS_LINES,
            f"{PLAN} needs one status note of at most {STATUS_LINES} lines, replace the old one")
    require(all(line.startswith("|") for line in claims.split("\n") if line),
            f"only the Claims table may follow the status note in {PLAN}")


def reports(files, pattern=DAY, require_unique_h2=False):
    """Map each rendered report heading to its inclusive line range."""
    result = {}
    for path, blob in sorted(days(files, pattern).items()):
        lines = blob.decode().splitlines()
        entries = [(n, key) for n, key in headings(lines) if lines[n-1].startswith("## ")]
        require(entries and entries[0][0] == 1, f"missing first report {path}")
        seen_bases = set()
        for j, (n, key) in enumerate(entries):
            end = entries[j+1][0] - 1 if j+1 < len(entries) else len(lines)
            require(lines[n-1][3:13] == pattern.fullmatch(path)[1].replace("/", "-"),
                    f"wrong date at {path}:{n}")
            if require_unique_h2:
                base = slug(lines[n-1][3:].strip())
                require(base not in seen_bases, f"duplicate heading at {path}:{n}")
                seen_bases.add(base)
            result[path + "#" + key] = (n, end, lines)
    return result


def table(text, section, width):
    marker = f"## {section}\n"
    require(text.count(marker) == 1, f"missing or duplicate {section} section")
    block = text.split(marker)[1].split("\n## ", 1)[0]
    rows = []
    for line in block.splitlines():
        if line.startswith("|"):
            row = [cell.strip() for cell in line[1:-1].split("|")]
            require(line.endswith("|") and len(row) == width, f"malformed {section} row {line}")
            rows.append(row)
    require(len(rows) >= 2, f"missing {section} table")
    return rows[2:]


def target(source, url):
    path, sep, key = url.partition("#")
    dest = posixpath.normpath(posixpath.join(posixpath.dirname(source), path)) if path else source
    return dest + sep + key


def names_id(line, ident):
    return str(ident) in re.findall(r"#([0-9]+)\b", line)


def evidence(cell, catalog, ident, first=False, source=INDEX):
    link = LINK.fullmatch(cell)
    require(link, f"bad evidence link for #{ident}")
    dest = target(source, link[2])
    require(dest in catalog, f"missing report for #{ident} at {dest}")
    start, end, lines = catalog[dest]
    label = re.fullmatch(r"(\d{2}/\d{2}) L(\d+)", link[1])
    require(label and label[1] == lines[start-1][8:13].replace("-", "/"), f"bad date for #{ident}")
    n = int(label[2])
    require(start <= n <= end and lines[n-1].strip(), f"line outside report for #{ident}")
    if first:
        require(names_id(lines[n-1], ident), f"wrong first finding #{ident}")
    return dest, n


def trace_locations(files, parts, catalog):
    """Resolve the frozen reconciliation's baseline line numbers independently."""
    locations = {}
    offset = 0
    for path, part in parts.items():
        lines = part.count(b"\n")
        for n in range(1, lines + 1):
            locations[offset + n] = path, n
        offset += lines
    trace = {}
    text = files[TRACE].decode()
    links = dict(re.findall(r"^\[r(\d+)\]: (\S+)$", text, re.M))
    for label, n in re.findall(r"\[(\d+)\]\[r(\d+)\]", text):
        require(label == n, f"trace label {label} disagrees with report {n}")
        dest = target(TRACE, links[n])
        require(dest in catalog and (dest.split("#")[0], catalog[dest][0]) == locations[int(n)],
                f"bad intermediate report at baseline line {n}")
    for line in text.splitlines():
        if not line.startswith('| <a id="trace-'):
            continue
        label, priority, _, status, first, _, _, decision, _ = line[1:-1].split("|")
        match = re.fullmatch(r'<a id="trace-(\d+)"></a>#\1', label.strip())
        require(match, f"malformed trace anchor {label}")
        i = int(match[1])
        require(i not in trace, f"duplicate trace #{i}")
        refs = []
        for cell in (first, decision):
            link = LINK.fullmatch(cell.strip())
            require(link and link[1].isdigit(), f"bad trace evidence #{i}")
            path, n = locations[int(link[1])]
            dest = target(TRACE, link[2])
            if path == LEGACY:
                require(dest == LEGACY, f"wrong status history #{i}")
            else:
                require(dest in catalog and dest.split("#")[0] == path, f"wrong trace date #{i}")
                start, end, _ = catalog[dest]
                require(start <= n <= end, f"wrong trace heading #{i}")
            refs.append((dest, n))
        trace[i] = (priority.strip(), status.strip(), *refs)
    require(set(trace) == set(range(1, 530)), "incomplete migration trace")
    return trace


def findings(index):
    for label, priority, area, description, state, first, last in table(index, "Findings", 7):
        match = re.fullmatch(r'<a id="finding-([1-9]\d*)"></a>(.+)', label)
        require(match, f"invalid ID anchor {label}")
        i = int(match[1])
        expected = f"[#{i}](../{Path(TRACE).name}#trace-{i})" if i <= 529 else f"#{i}"
        require(match[2] == expected, f"missing or unexpected trace link #{i}")
        yield i, priority, area, description, state, first, last


def check_tables(files, catalog, today, parts, previous=None):
    register = files[REGISTER].decode()
    index = files[INDEX].decode()
    tick = re.findall(r"^Last updated (\S+)$", register, re.M)
    require(len(tick) == 1 and date.fromisoformat(tick[0]) <= today
            and tick[0] >= max(days(files))[-13:-3].replace("/", "-"), "wrong register date")
    trace = trace_locations(files, parts, catalog)
    allocated, active = set(), {}
    totals = Counter()
    prior = {}
    migration = previous is None or INDEX not in previous
    if not migration:
        prior = {i: (priority, state) for i, priority, _, _, state, _, _
                 in findings(previous[INDEX].decode())}
    for i, priority, area, description, state, first, last in findings(index):
        require(i not in allocated, f"duplicate or invalid finding #{i}")
        allocated.add(i)
        require(state in ACTIVE + CLOSED and priority in PRIORITIES and area and description,
                f"invalid state, priority or scope for #{i}")
        begin = evidence(first, catalog, i, True)
        finish = evidence(last, catalog, i)
        require((begin[0].split("#")[0], begin[1]) <= (finish[0].split("#")[0], finish[1]),
                f"reversed evidence for #{i}")
        if i in trace:
            original_priority, original_state, initial, _ = trace[i]
            require(initial == begin, f"first evidence changed for #{i}")
            # The migration has no parent index. Its reviewed trace covers
            # even rows whose latest link points to the reconciliation.
            if migration:
                require((priority, state) == (original_priority, original_state),
                        f"disposition differs from migration trace for #{i}")
        # Historical group decisions sometimes omit individual IDs. All
        # subsequent changes must name the exact ID in an appended report.
        changed = i in prior and prior[i] != (priority, state)
        if changed:
            path = finish[0].split("#")[0]
            # History validation already guarantees ordered, append-only files.
            committed = previous.get(path, b"").count(b"\n")
            require(catalog[finish[0]][0] > committed,
                    f"changed priority or state requires a new report for #{i}")
        if changed or i not in trace or finish != trace[i][3]:
            lines = catalog[finish[0]][2]
            require(names_id(lines[finish[1]-1], i), f"wrong latest line for #{i}")
        if state in ACTIVE:
            active[i] = (priority, state, area, finish)
            totals[priority, state] += 1
    require(trace.keys() <= allocated, "missing ID from migration")
    require(prior.keys() <= allocated, "committed finding removed")
    for section in ("Reservations", "Abandoned reservations"):
        for label, author, stamp, subject in table(register, section, 4):
            require(re.fullmatch(r"#[1-9]\d*", label) and author and subject
                    and date.fromisoformat(stamp) <= today, f"bad reservation {label}")
            i = int(label[1:])
            require(i not in allocated, f"duplicate reservation #{i}")
            allocated.add(i)
    require(max(allocated) == len(allocated),
            "missing ID or unexplained gap")
    require(re.findall(r"^Next finding number #(\d+)$", register, re.M) == [str(len(allocated)+1)],
            "wrong next ID")
    for label, priority, state, area, work, latest in table(register, "Active findings", 6):
        match = re.fullmatch(r"\[#(\d+)\]\(docs/audits/INDEX.md#finding-\1\)", label)
        require(match and work, f"bad active row {label}")
        i = int(match[1])
        require(active.pop(i, None) == (priority, state, area, evidence(latest, catalog, i, source=REGISTER)),
                f"active/index mismatch for #{i}")
    require(not active, f"missing active findings {list(active)}")
    expected = [[p] + [str(totals[p, s]) for s in ACTIVE] for p in PRIORITIES]
    require(table(register, "Current counts", 6) == expected, "stale priority totals")
    latest = table(register, "Recent audits", 2)
    require(len(latest) == 5, "expected five recent reports")
    for (cell, summary), dest in zip(latest, reversed(catalog)):
        link = LINK.fullmatch(cell)
        heading, _, lines = catalog[dest]
        require(link and summary and link[2] == dest and link[1].startswith(lines[heading-1][3:13]),
                f"stale recent report, expected {dest}")
    calendar = table(index, "Calendar", 2)
    expected = [[f"[{p[-13:-3].replace('/', '-')}]({p[len(ARCHIVE):]})", str(count)]
                for p, count in Counter(key.split("#")[0] for key in catalog).items()]
    require(calendar == expected, "stale report calendar")
    return len(allocated)


def check_links(files, catalog, parts, rev=None, perf_active=False, log_active=False,
                plan_active=False):
    anchors = set(catalog)
    indexed = [INDEX, REGISTER, TRACE, "AGENTS.md", PERF_FRONT]
    if perf_active:
        indexed.extend(sorted(days(files, PERF_DAY)))
    if log_active:
        indexed.extend([LOG_FRONT, *sorted(days(files, LOG_DAY))])
    if plan_active:
        indexed.extend([PLAN, STATUS])
    for path in indexed:
        text = files[path].decode()
        anchors.update(path + "#" + anchor for _, anchor in headings(text.splitlines()))
        anchors.update(path + "#" + key for key in re.findall(r'<a id="([^"]+)"></a>', text))
    dirs = set()
    for path in files:
        parent = posixpath.dirname(path)
        while parent:
            dirs.add(parent)
            parent = posixpath.dirname(parent)
    # Imported Markdown is immutable. Its four moved links have live alternatives.
    alternatives = Counter()
    extra = set()
    sources = [INDEX, REGISTER, TRACE, *days(files)]
    if perf_active:
        sources.extend([PERF_FRONT, *sorted(days(files, PERF_DAY))])
    if log_active:
        sources.extend([LOG_FRONT, *sorted(days(files, LOG_DAY))])
    if plan_active:
        sources.extend([PLAN, STATUS])
    for path in sources:
        imported = parts.get(path, b"")
        text = files[path][len(imported):].decode()
        for n, line in enumerate(text.split("\n"), imported.count(b"\n") + 1):
            for _, url in LINK.findall(line):
                if url.startswith(("http://", "https://")):
                    continue
                key = target(path, url)
                if path == STATUS and key.startswith("build/"):
                    continue  # One old note links to a local mockup outside Git.
                if key not in anchors and key not in files:
                    name, _, anchor = key.partition("#")
                    if not anchor and name.rstrip("/") in dirs:
                        continue
                    if (perf_active and name == PERF_FRONT and anchor
                            and n <= PERF_MOVED_UNTIL.get(path, 0)
                            and re.match(r"^\d{4}-\d{2}-\d{2}-", anchor)):
                        moved = PERF_ARCHIVE + anchor[:10].replace("-", "/") + ".md#" + anchor
                        require(moved in anchors, f"missing moved performance heading {key}")
                        continue
                    require(name and name not in files and not name.startswith(("/", "../", ".git/")),
                            f"broken link in {path}: {url}")
                    # Decide here. The set no longer knows where a link came from.
                    extra.add((key, name in MOVED and n <= MOVED_UNTIL.get(path, 0)))
                if path == INDEX:
                    alternatives[key] += 1
    if extra:
        names = {key.partition("#")[0] for key, _ in extra}
        linked = snapshot(rev, names | {MOVED[name] for name in names & MOVED.keys()})
        for key, older in sorted(extra):
            name, _, anchor = key.partition("#")
            if older and name not in linked:
                name = MOVED[name]
            require(name in linked, f"missing target {key}")
            if anchor:
                lines = linked[name].decode().splitlines()
                numeric = re.fullmatch(r"L(\d+)(?:-L(\d+))?", anchor)
                if numeric:
                    require(1 <= int(numeric[1]) <= int(numeric[2] or numeric[1]) <= len(lines),
                            f"invalid line in {key}")
                else:
                    require(anchor in dict(headings(lines)).values(), f"missing heading {key}")
    expected_alternatives = dict(EXCEPTIONS)
    if perf_active:
        expected_alternatives[10941] = (
            PERF_ARCHIVE
            + "2026/12/09.md#2026-12-09-codex-gpt-6--processes-cgroup-ownership-watches-168172"
        )
    for path, count in Counter(expected_alternatives.values()).items():
        require(alternatives[path] >= count, f"missing alternative for {path}")
    found = {}
    for n, line in enumerate(b"".join(parts.values()).decode().splitlines(), 1):
        for _, url in LINK.findall(re.sub(r"`[^`]*`", "", line)):
            if not url.startswith(("http://", "https://")):
                found[n] = url
    require(found == EXCEPTIONS, f"unexpected legacy links {found}")


def validate(files, previous, today, parts, rev=None, perf_parts=None, log_parts=None):
    check_history(files, previous, today, parts)
    perf_active = has_perf(files) or has_perf(previous)
    if perf_active:
        require(perf_parts is not None, "missing performance baseline")
        check_performance_history(files, previous, today, perf_parts)
        perf_entries = reports(files, PERF_DAY, require_unique_h2=True)
    log_active = has_log(files) or has_log(previous)
    if log_active:
        require(log_parts is not None, "missing changelog baseline")
        log_entries = check_changelog(files, previous, today, log_parts)
    plan_active = STATUS in files or STATUS in previous
    if plan_active:
        check_plan(files)
    catalog = reports(files)
    count = check_tables(files, catalog, today, parts, previous)
    if INDEX in previous:
        before = re.search(rb"(?m)^Next finding number #(\d+)$", previous[REGISTER])
        require(before and count + 1 >= int(before[1]), "allocated numbers lost")
        require(files[TRACE] == previous[TRACE], "change to historical trace, append a correction instead")
        abandoned = table(previous[REGISTER].decode(), "Abandoned reservations", 4)
        current = table(files[REGISTER].decode(), "Abandoned reservations", 4)
        require(all(row in current for row in abandoned), "abandoned ID reused")
    check_links(files, catalog, parts, rev, perf_active=perf_active, log_active=log_active,
                plan_active=plan_active)
    summary = f"{count} IDs, {len(catalog)} reports, {len(days(files))} days, baseline SHA-256 {DIGEST}"
    if perf_active:
        summary += f"; perf {len(perf_entries)} entries, {len(days(files, PERF_DAY))} days"
    if log_active:
        summary += f"; changelog {log_entries} entries, {len(days(files, LOG_DAY))} days"
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--commit", help="compare a migration or later commit with its first parent")
    args = parser.parse_args()
    try:
        parts = split(git("show", BASE + ":AUDIT.md"))
    except subprocess.CalledProcessError:
        sys.exit(f"Audit check incomplete. Git history must include {BASE}.")
    try:
        perf_parts = split_performance(git("show", PERF_BASE + ":" + PERF_FRONT))
    except subprocess.CalledProcessError:
        sys.exit(f"Audit check incomplete. Git history must include {PERF_BASE}.")
    try:
        log_parts = split_changelog(git("show", LOG_BASE + ":" + LOG_FRONT))
    except subprocess.CalledProcessError:
        sys.exit(f"Audit check incomplete. Git history must include {LOG_BASE}.")
    if args.commit:
        rev = git("rev-parse", "--verify", "--end-of-options", args.commit + "^{commit}").decode().strip()
        stamp = int(git("show", "-s", "--format=%ct", rev))
        day = datetime.fromtimestamp(stamp, ZONE).date()
        print(rev, validate(snapshot(rev), snapshot(rev + "^"), day, parts, rev, perf_parts, log_parts))
    else:
        previous = snapshot("HEAD")
        today = datetime.now(ZONE).date()
        staged = snapshot(":")
        if staged == previous and MANIFEST not in previous:
            print("Index still at unsplit baseline.")
        else:
            print("Index:", validate(staged, previous, today, parts, ":", perf_parts, log_parts))
        print("Working tree:", validate(snapshot(None), previous, today, parts, None, perf_parts, log_parts))


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(f"Audit check failed: {error}")
