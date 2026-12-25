#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the audit checker on scratch copies, without writing Git or project files."""

from datetime import date, datetime, timezone
import importlib.util
from pathlib import Path
import re
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("audits", Path(__file__).with_name("check-audits.py"))
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)

SNAPSHOT = audit.snapshot
DAY = audit.ARCHIVE + "2026/12/23.md"
NEXT = audit.ARCHIVE + "2026/12/24.md"
TODAY = date(2026, 12, 23)
TOMORROW = date(2026, 12, 24)


def report(day=23, title="Correction"):
    return f"## 2026-12-{day}, Test (fixture) — {title}\n\nNo new findings.\n".encode()


class ArchiveTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.original = audit.git("show", audit.BASE + ":AUDIT.md")
        cls.parts = audit.split(cls.original)
        cls.parent = {**cls.parts, audit.MANIFEST: audit.manifest(cls.parts)}
        cls.parent[DAY] += b"\n" + report(title="First new entry")

    def setUp(self):
        self.files = self.parent.copy()

    def check(self, day=TODAY):
        audit.check_history(self.files, self.parent, day, self.parts)

    def test_migration(self):
        audit.check_history(self.files, {audit.REGISTER: self.original}, TODAY, self.parts)

    def test_same_day_correction(self):
        self.files[DAY] += b"\n" + report()
        self.check()

    def test_delayed_append(self):
        self.files[DAY] += b"\n" + report()
        self.check(TOMORROW)

    def test_delayed_new_day(self):
        self.files[NEXT] = report(24)
        self.check(date(2026, 12, 25))

    def test_multiple_days(self):
        self.files[DAY] += b"\n" + report()
        self.files[NEXT] = report(24)
        self.check(TOMORROW)

    def test_old_append(self):
        self.files[DAY.replace("23.md", "22.md")] += b"\n" + report(22)
        with self.assertRaisesRegex(ValueError, "older day"):
            self.check()

    def test_backdated_creation(self):
        self.files[DAY.replace("23.md", "01.md")] = report(1)
        with self.assertRaisesRegex(ValueError, "backdated"):
            self.check()

    def test_future(self):
        self.files[NEXT] = report(24)
        with self.assertRaisesRegex(ValueError, "future"):
            self.check()

    def test_wrong_day(self):
        self.files[NEXT] = report(23)
        with self.assertRaisesRegex(ValueError, "out-of-order"):
            self.check(TOMORROW)

    def test_reversed_dates(self):
        self.files[NEXT] = report(24) + report(23)
        with self.assertRaisesRegex(ValueError, "out-of-order"):
            self.check(TOMORROW)

    def test_incomplete_report(self):
        for suffix in (b"\n", b"stray text\n", report().split(b"\n")[0]+b"\n", report()[:-1]):
            with self.subTest(suffix=suffix), self.assertRaises(ValueError):
                self.files[DAY] = self.parent[DAY] + suffix
                self.check()

    def test_committed_edit_after_import(self):
        self.files[DAY] = self.files[DAY].replace(b"First new entry", b"Edited")
        with self.assertRaisesRegex(ValueError, "committed bytes"):
            self.check()

    def test_later_day_protected(self):
        self.parent = {**self.parent, NEXT: report(24)}
        for changed in (b"", report(24, "Edited"), report(24)[:-1]):
            with self.subTest(changed=changed), self.assertRaisesRegex(ValueError, "committed bytes"):
                self.files[NEXT] = changed
                self.check(TOMORROW)

    def test_delete_or_rename(self):
        self.parent = {**self.parent, NEXT: report(24)}
        with self.assertRaisesRegex(ValueError, "committed bytes"):
            self.check(TOMORROW)
        self.files[NEXT.replace("24.md", "25.md")] = report(25)
        with self.assertRaisesRegex(ValueError, "committed bytes"):
            self.check(date(2026, 12, 25))

    def test_imported_byte(self):
        self.files[DAY] = b"!" + self.files[DAY][1:]
        with self.assertRaisesRegex(ValueError, "imported bytes"):
            self.check()

    def test_imported_prefix_truncated(self):
        self.files[DAY] = self.parts[DAY][:-1]
        with self.assertRaisesRegex(ValueError, "truncated"):
            self.check()

    def test_legacy(self):
        self.files[audit.LEGACY] += b"x"
        with self.assertRaisesRegex(ValueError, "legacy"):
            self.check()

    def test_commit_uses_phoenix_day_and_parent(self):
        # 03:00 UTC on Dec 24 is still the 23rd in Phoenix. Simulate Git
        # metadata without creating a commit or modifying the user's index.
        stamp = datetime(2026, 12, 24, 3, tzinfo=timezone.utc)
        perf_orig = audit.git("show", audit.PERF_BASE + ":" + audit.PERF_FRONT)
        log_orig = audit.git("show", audit.LOG_BASE + ":" + audit.LOG_FRONT)
        responses = [self.original, perf_orig, log_orig, b"revision", str(int(stamp.timestamp())).encode()]
        with (patch("sys.argv", ["check-audits.py", "--commit", "HEAD"]),
              patch.object(audit, "git", side_effect=responses),
              patch.object(audit, "snapshot", side_effect=lambda rev: rev),
              patch.object(audit, "validate") as validate, patch("builtins.print")):
            audit.main()
        self.assertEqual(validate.call_args.args[:3], ("revision", "revision^", TODAY))

    def test_duplicate_heading_suffix(self):
        entries = list(audit.headings(["## Same", "## Same", "## Same-1", "## Same"]))
        self.assertEqual([a for _, a in entries], ["same", "same-1", "same-1-1", "same-2"])

    def test_manifest(self):
        self.files[audit.MANIFEST] += b"untracked row"
        with self.assertRaisesRegex(ValueError, "manifest"):
            self.check()


class RegisterTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.parts = audit.split(audit.git("show", audit.BASE + ":AUDIT.md"))
        # Use the migration as a fixed fixture even after live statuses change.
        migration = audit.git("log", "-1", "--diff-filter=A", "--format=%H",
                              "HEAD", "--", audit.INDEX).decode().strip()
        cls.migration = migration or None
        cls.files = audit.snapshot(cls.migration)
        cls.catalog = audit.reports(cls.files)
        cls.today = datetime.now(audit.ZONE).date()
        cls.register = cls.files[audit.REGISTER].decode()
        cls.index = cls.files[audit.INDEX].decode()
        cls.first = next(line for line in cls.index.splitlines() if 'id="finding-1"' in line)

    def tables(self, index=None, register=None):
        files = self.files.copy()
        if index is not None:
            files[audit.INDEX] = index.encode()
        if register is not None:
            files[audit.REGISTER] = register.encode()
        return audit.check_tables(files, self.catalog, self.today, self.parts)

    def test_valid(self):
        self.assertGreaterEqual(self.tables(), 529)

    def test_missing(self):
        with self.assertRaisesRegex(ValueError, "missing ID"):
            self.tables(index=self.index.replace(self.first, ""))

    def test_duplicate(self):
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.tables(index=self.index.replace(self.first, self.first + "\n" + self.first))

    def test_reservation(self):
        number = self.tables() + 1
        updated = self.register.replace(f"Next finding number #{number}", f"Next finding number #{number+1}")
        header = "| ID | Author | Date | Subject |\n| --- | --- | --- | --- |"
        row = f"\n| #{number} | Test | 2026-12-23 | Example |"
        self.assertEqual(self.tables(register=updated.replace(header, header+row)), number)
        with self.assertRaisesRegex(ValueError, "duplicate reservation"):
            self.tables(register=updated.replace(header, header+row+row))

    def test_explained_gap(self):
        number = self.tables() + 1
        updated = self.register.replace(f"Next finding number #{number}", f"Next finding number #{number+1}")
        header = "| ID | Author | Date | Reason |\n| --- | --- | --- | --- |"
        row = f"\n| #{number} | Test | 2026-12-23 | Duplicate issue |"
        self.assertEqual(self.tables(register=updated.replace(header, header+row)), number)

    def test_stale_total(self):
        with self.assertRaisesRegex(ValueError, "stale priority"):
            self.tables(register=self.register.replace("| P1 |", "| P1 | 9", 1))

    def test_next(self):
        with self.assertRaisesRegex(ValueError, "wrong next"):
            self.tables(register=self.register.replace("Next finding number #", "Next finding number #9"))

    def test_bad_anchor(self):
        with self.assertRaisesRegex(ValueError, "missing report"):
            self.tables(index=self.index.replace(self.first, self.first.replace(".md#20", ".md#wrong-20")))

    def test_line_outside_report(self):
        changed = re.sub(r"L\d+\]", "L999999]", self.first, count=1)
        with self.assertRaisesRegex(ValueError, "outside report"):
            self.tables(index=self.index.replace(self.first, changed))

    def test_wrong_state(self):
        cells = self.first.split("|")
        cells[5] = " Probably fixed "
        with self.assertRaisesRegex(ValueError, "invalid state"):
            self.tables(index=self.index.replace(self.first, "|".join(cells)))

    def test_recent(self):
        with self.assertRaisesRegex(ValueError, "recent report"):
            start, marker, recent = self.register.partition("## Recent audits")
            self.tables(register=start + marker + recent.replace(".md#20", ".md#wrong-20"))

    def test_broken_replacement(self):
        files = self.files.copy()
        files[audit.INDEX] = files[audit.INDEX].replace(b"AGENTS.md#layout", b"AGENTS.md#missing")
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(files, self.catalog, self.parts)

    def test_bad_intermediate_reference(self):
        bad = self.files[audit.TRACE].replace(b"[r1310]: audits/", b"[r1310]: missing/")
        files = {**self.files, audit.TRACE: bad}
        with self.assertRaisesRegex(ValueError, "intermediate report"):
            audit.check_tables(files, self.catalog, self.today, self.parts)

    def test_wrong_calendar(self):
        with self.assertRaisesRegex(ValueError, "calendar"):
            self.tables(index=self.index.replace("[2026-12-02]", "[2026-12-01]"))

    def append_report(self, title, body, day=TODAY):
        files = self.files.copy()
        stamp = day.isoformat()
        path = audit.ARCHIVE + day.strftime("%Y/%m/%d.md")
        title = f"{stamp}, Reviewer (fixture) — {title}"
        blob = files.get(path, b"")
        if blob:
            blob += b"\n"
        n = blob.count(b"\n") + 3
        files[path] = blob + f"## {title}\n\n{body}\n".encode()
        dest = path + "#" + audit.slug(title)
        link = f"[{stamp[5:].replace('-', '/')} L{n}]({dest[len(audit.ARCHIVE):]})"
        index = self.index
        calendar = f"| [{stamp}]({path[len(audit.ARCHIVE):]}) |"
        count = sum(k.startswith(path + "#") for k in self.catalog)
        if count:
            index = index.replace(f"{calendar} {count} |", f"{calendar} {count+1} |")
        else:
            last = index.split("## Calendar\n")[1].split("\n\n###")[0].splitlines()[-1]
            index = index.replace(last, last + f"\n{calendar} 1 |")
        register = re.sub(r"Last updated [0-9-]+", "Last updated " + stamp, self.register)
        start, marker, recent = register.partition("## Recent audits\n")
        entries = recent.strip().splitlines()
        register = start + marker + "\n" + "\n".join(entries[:2] + [f"| [{stamp} · Example]({dest}) | Test |"] + entries[2:6]) + "\n"
        files[audit.REGISTER] = register.encode()
        files[audit.INDEX] = index.encode()
        return files, link

    @staticmethod
    def revise(files, ident, *, state=None, priority=None, latest=None):
        index = files[audit.INDEX].decode()
        line = next(row for row in index.splitlines() if f'id="finding-{ident}"' in row)
        cells = line.split("|")
        for column, value in ((2, priority), (5, state), (7, latest)):
            if value is not None:
                cells[column] = f" {value} "
        return {**files, audit.INDEX: index.replace(line, "|".join(cells)).encode()}

    def test_close_188_without_report(self):
        files = self.revise(self.files, 188, state="Verified in code")
        # Remove the active row and correct the count too. The tables agree.
        register = re.sub(r"(?m)^\| \[#188\].*\n", "", self.register)
        register = register.replace("| P3 | 1 | 0 | 0 | 0 | 0 |", "| P3 | 0 | 0 | 0 | 0 | 0 |")
        files[audit.REGISTER] = register.encode()
        with self.assertRaisesRegex(ValueError, "new report for #188"):
            audit.validate(files, self.files, self.today, self.parts)

    def test_change_111_acceptance(self):
        files = self.revise(self.files, 111, state="Deferred")
        with self.assertRaisesRegex(ValueError, "new report for #111"):
            audit.validate(files, self.files, self.today, self.parts)

    def test_change_292_deferral(self):
        files = self.revise(self.files, 292, state="Accepted")
        with self.assertRaisesRegex(ValueError, "new report for #292"):
            audit.validate(files, self.files, self.today, self.parts)

    def test_change_408_priority(self):
        files = self.revise(self.files, 408, priority="P2")
        with self.assertRaisesRegex(ValueError, "new report for #408"):
            audit.validate(files, self.files, self.today, self.parts)

    def test_migration_checks_reconciled_rows(self):
        files = self.revise(self.files, 111, state="Deferred")
        baseline = {audit.REGISTER: b"".join(self.parts.values())}
        with self.assertRaisesRegex(ValueError, "migration trace for #111"):
            audit.validate(files, baseline, self.today, self.parts)

    def test_changed_state_with_new_report(self):
        files, link = self.append_report("Decision", "User deferred #111 for this test.")
        updated = self.revise(files, 111, state="Deferred", latest=link)
        audit.validate(updated, self.files, self.today, self.parts)
        # Even another later mention already in the parent cannot be reused.
        with self.assertRaisesRegex(ValueError, "new report for #111"):
            audit.validate(updated, files, self.today, self.parts)

    def test_changed_priority_on_new_day(self):
        files, link = self.append_report("Reclassification", "#408 raised to P2 for this test.", TOMORROW)
        updated = self.revise(files, 408, priority="P2", latest=link)
        audit.validate(updated, self.files, TOMORROW, self.parts)

    def test_wrong_id_on_new_line(self):
        files, link = self.append_report("Decision", "User deferred #1110 for this test.")
        updated = self.revise(files, 111, state="Deferred", latest=link)
        with self.assertRaisesRegex(ValueError, "wrong latest line for #111"):
            audit.validate(updated, self.files, self.today, self.parts)

    def test_later_report_and_finding(self):
        i = self.tables() + 1
        files, link = self.append_report("New test finding", f"- #{i} P3. Test.")
        path = DAY
        row = f'| <a id="finding-{i}"></a>#{i} | P3 | Test | Example | Open | {link} | {link} |'
        index = files[audit.INDEX].decode().replace(self.first, self.first + "\n" + row)
        register = files[audit.REGISTER].decode()
        register = register.replace(f"Next finding number #{i}", f"Next finding number #{i+1}")
        header = "| ID | Priority | State | Area | Remaining work or decision | Latest report |\n| --- | --- | --- | --- | --- | --- |"
        ref = link.replace("](", "](" + audit.ARCHIVE)
        register = register.replace(header, header + f"\n| [#{i}]({audit.INDEX}#finding-{i}) | P3 | Open | Test | Example | {ref} |")
        register = re.sub(r"\| P3 \| (\d+) \|", lambda m: f"| P3 | {int(m[1])+1} |", register, count=1)
        files[audit.REGISTER] = register.encode()
        files[audit.INDEX] = index.encode()
        audit.validate(files, self.files, self.today, self.parts)
        without_row = {**files, audit.REGISTER: re.sub(rf"(?m)^\| \[#{i}\].*\n", "", register).encode()}
        with self.assertRaisesRegex(ValueError, "missing active findings"):
            audit.check_tables(without_row, audit.reports(files), self.today, self.parts)
        closed = {**files, audit.INDEX: index.replace(row, row.replace(" Open ", " Accepted ")).encode()}
        with self.assertRaisesRegex(ValueError, "active/index mismatch"):
            audit.check_tables(closed, audit.reports(files), self.today, self.parts)
        # Change both tables consistently on a post-migration ID.
        updated = self.revise(files, i, state="Accepted")
        updated[audit.REGISTER] = without_row[audit.REGISTER].replace(
            b"| P3 | 2 |", b"| P3 | 1 |")
        with self.assertRaisesRegex(ValueError, f"new report for #{i}"):
            audit.validate(updated, files, self.today, self.parts)
        # The committed new text has the same append-only protection.
        edited = files.copy()
        edited[path] = edited[path][:-2] + b"!\n"
        with self.assertRaisesRegex(ValueError, "committed bytes"):
            audit.validate(edited, files, self.today, self.parts)


class MovedPlansTest(unittest.TestCase):
    """Old links to the six plans that moved to docs/plans/ on 2026-12-24."""
    CONTROL = "docs/PLAN-APP-CONTROL.md"
    COLOURS = "docs/PLAN-TEMPERATURE-COLOURS.md"
    LINK = b"[plan](../../../PLAN-APP-CONTROL.md#example)"

    @classmethod
    def setUpClass(cls):
        RegisterTest.setUpClass()
        cls.parts = RegisterTest.parts
        cls.before = {path: b"## Example\n" + b"text\n" * 300 for path in audit.MOVED}
        cls.after = {audit.MOVED[path]: blob for path, blob in cls.before.items()}

    def setUp(self):
        self.files = RegisterTest.files.copy()
        self.files[NEXT] = report(24)

    def put(self, path, line, link):
        """Write a link on the given line of the whole file."""
        rows = self.files[path].split(b"\n")
        rows += [b""] * (line - len(rows))
        rows[line-1] = link
        self.files[path] = b"\n".join(rows) + b"\n"

    def check(self, plans, rev=None):
        views = plans if isinstance(plans, dict) and rev in plans else {rev: plans}

        def snapshot(view, names):
            # Everything but the plans comes from the migration.
            others = {name for name in names if not re.match(r"docs/(plans/)?PLAN-", name)}
            found = SNAPSHOT(RegisterTest.migration, others) if others else {}
            return {**found, **{name: blob for name, blob in views[view].items() if name in names}}
        with patch.object(audit, "snapshot", side_effect=snapshot):
            audit.check_links(self.files, audit.reports(self.files), self.parts, rev)

    def fails(self, why, plans, rev=None):
        with self.assertRaisesRegex(ValueError, why):
            self.check(plans, rev)

    def test_before_and_after(self):
        self.put(NEXT, 756, self.LINK)
        self.check(self.before)
        self.check(self.after)

    def test_later_link_on_the_same_day(self):
        self.put(NEXT, 756, self.LINK)
        self.put(NEXT, 757, self.LINK)
        self.check(self.before)
        self.fails("missing target", self.after)

    def test_lines_count_the_imported_part(self):
        self.assertGreater(self.parts[DAY].count(b"\n"), 800)
        self.put(DAY, 1659, self.LINK)
        self.check(self.after)
        self.put(DAY, 1660, self.LINK)
        self.fails("missing target", self.after)

    def test_index_and_register(self):
        for path, link in ((audit.INDEX, b"[plan](../PLAN-APP-CONTROL.md)"),
                           (audit.REGISTER, b"[plan](docs/PLAN-APP-CONTROL.md)")):
            with self.subTest(path=path):
                self.setUp()
                self.files[path] += link + b"\n"
                self.check(self.before)
                self.fails("missing target", self.after)

    def test_other_day(self):
        path = NEXT.replace("24.md", "25.md")
        self.files[path] = report(25) + self.LINK + b"\n"
        self.fails("missing target", self.after)
        self.files[path] = report(25) + self.LINK.replace(b"PLAN-", b"plans/PLAN-") + b"\n"
        self.check(self.after)

    def test_plan_that_is_not_listed(self):
        self.put(NEXT, 700, b"[plan](../../../PLAN-MENU.md)")
        self.fails("missing target", {**self.after, "docs/plans/PLAN-MENU.md": b"## Menu\n"})

    def test_missing_in_both_places(self):
        self.put(NEXT, 700, self.LINK)
        del (after := self.after.copy())[audit.MOVED[self.CONTROL]]
        self.fails("missing target", after)

    def test_heading_and_line_in_the_moved_file(self):
        self.put(NEXT, 700, self.LINK)
        self.fails("missing heading", {**self.after, audit.MOVED[self.CONTROL]: b"## Other\n"})
        # The trace links to line 115 of this one.
        self.fails("invalid line", {**self.after, audit.MOVED[self.COLOURS]: b"text\n" * 114})

    def test_old_place_comes_first(self):
        self.put(NEXT, 700, self.LINK)
        self.fails("missing heading", {**self.after, self.CONTROL: b"## Other\n"})

    def test_each_view_on_its_own(self):
        self.put(NEXT, 700, self.LINK)
        for staged, work in ((self.before, self.after), (self.after, self.before)):
            views = {":": staged, None: work}
            self.check(views, ":")
            self.check(views, None)
        del (staged := self.after.copy())[audit.MOVED[self.CONTROL]]
        views = {":": staged, None: self.after}
        self.check(views, None)
        self.fails("missing target", views, ":")


def perf_entry(day=24, title="Checker timings", body="Pinned median 180 ms."):
    return f"## 2026-12-{day:02d}, Test (fixture) — {title}\n\n{body}\n".encode()


class PerformanceArchiveTest(unittest.TestCase):
    """Performance split preservation, append-only rules, redactions and cutoff links."""
    PDAY = audit.PERF_ARCHIVE + "2026/12/24.md"
    PNEXT = audit.PERF_ARCHIVE + "2026/12/25.md"
    POLD = audit.PERF_ARCHIVE + "2026/12/10.md"
    FRONT = (
        b"# Performance\n\n"
        b"Daily logs live in [docs/performance/](performance/).\n"
        b"See [the layout guide](../AGENTS.md#layout).\n\n"
        b"## How to measure\n\nRelease builds only.\n"
    )
    OLD_INDEX_LINK = b"[docs/PERFORMANCE.md](../../docs/PERFORMANCE.md#2026-12-09-codex-gpt-6--processes-cgroup-ownership-watches-168172)"
    NEW_INDEX_LINK = b"[docs/performance/2026/12/09.md](../performance/2026/12/09.md#2026-12-09-codex-gpt-6--processes-cgroup-ownership-watches-168172)"

    @classmethod
    def setUpClass(cls):
        cls.parts = audit.split(audit.git("show", audit.BASE + ":AUDIT.md"))
        cls.perf_orig = audit.git("show", audit.PERF_BASE + ":" + audit.PERF_FRONT)
        cls.perf_parts = audit.split_performance(cls.perf_orig)
        cls.pre_split = SNAPSHOT(audit.PERF_BASE)
        cls.pre_parent = SNAPSHOT(audit.PERF_BASE + "^")
        cls.split = {
            **cls.pre_split,
            **cls.perf_parts,
            audit.PERF_FRONT: cls.FRONT,
            audit.INDEX: cls.pre_split[audit.INDEX].replace(cls.OLD_INDEX_LINK, cls.NEW_INDEX_LINK, 1),
        }
        cls.split["AGENTS.md"] = cls.split["AGENTS.md"].replace(
            b"(docs/PERFORMANCE.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver)",
            b"(docs/performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver)",
            1,
        )

    def validate(self, files, previous, day=TOMORROW, rev=None):
        def fake_snap(view, names):
            return SNAPSHOT(audit.PERF_BASE, names)
        with patch.object(audit, "snapshot", side_effect=fake_snap):
            return audit.validate(files, previous, day, self.parts, rev, self.perf_parts)

    def test_pre_split_commit_passes(self):
        out = self.validate(self.pre_split, self.pre_parent, TOMORROW, audit.PERF_BASE)
        self.assertNotIn("perf ", out)

    def test_split_commit_and_appended_timing(self):
        out = self.validate(self.split, self.pre_split)
        self.assertIn("perf 294 entries, 23 days", out)
        # Split commit may already carry a complete appended entry on the newest or a later day.
        with_same = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24)}
        self.assertIn("perf 295 entries, 23 days", self.validate(with_same, self.pre_split))
        with_next = {**self.split, self.PNEXT: perf_entry(25)}
        self.assertIn("perf 295 entries, 24 days", self.validate(with_next, self.pre_split, date(2026, 12, 25)))

    def test_split_wrong_parent_or_bad_replacement_fails(self):
        bad_parent = {**self.pre_split, audit.PERF_FRONT: self.perf_orig + b"\n"}
        with self.assertRaisesRegex(ValueError, "unsplit parent"):
            self.validate(self.split, bad_parent)
        # Missing link fix on Dec 5.
        d5 = audit.PERF_ARCHIVE + "2026/12/05.md"
        old_l, new_l = audit.PERF_LINK_FIXES[d5]
        bad_link = {**self.split, d5: self.split[d5].replace(new_l, old_l, 1)}
        with self.assertRaisesRegex(ValueError, "imported performance bytes"):
            self.validate(bad_link, self.pre_split)
        # Unmasked /home/ path on Dec 7 (wrong home replacement).
        d7 = audit.PERF_ARCHIVE + "2026/12/07.md"
        unmasked = {**self.split, d7: self.split[d7].replace(b"~/", b"/home/user/", 1)}
        with self.assertRaisesRegex(ValueError, "imported performance bytes"):
            self.validate(unmasked, self.pre_split)
        # Wrong expected home count in split_performance fails.
        with patch.dict(audit.PERF_HOME_COUNTS, {d7: 3}):
            with self.assertRaisesRegex(ValueError, "unexpected home path count"):
                audit.split_performance(self.perf_orig)

    def test_later_appends_and_delayed_midnight(self):
        same = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24)}
        self.validate(same, self.split, TOMORROW)
        # Written Dec 24, committed Dec 25.
        self.validate(same, self.split, date(2026, 12, 25))
        # New day Dec 25 committed Dec 26.
        nxt = {**self.split, self.PNEXT: perf_entry(25)}
        self.validate(nxt, self.split, date(2026, 12, 26))
        # Multi-day append.
        both = {**same, self.PNEXT: perf_entry(25)}
        self.validate(both, self.split, date(2026, 12, 25))

    def test_changed_or_truncated_old_entry_fails(self):
        # Imported baseline byte edited.
        edited_base = {**self.split, self.POLD: b"!" + self.split[self.POLD][1:]}
        with self.assertRaisesRegex(ValueError, "imported performance bytes"):
            self.validate(edited_base, self.split)
        # Imported baseline truncated.
        trunc_base = {**self.split, self.POLD: self.split[self.POLD][:-1]}
        with self.assertRaisesRegex(ValueError, "imported performance bytes"):
            self.validate(trunc_base, self.split)
        # Post-split committed entry edited.
        committed = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24, "UniquePostSplitEntry")}
        edited_new = {**committed, self.PDAY: committed[self.PDAY].replace(b"UniquePostSplitEntry", b"ChangedEntry")}
        with self.assertRaisesRegex(ValueError, "committed bytes lost"):
            self.validate(edited_new, committed)

    def test_deleted_folder_file_or_unexpected_file_fails(self):
        # Deleting entire docs/performance/ folder must fail (never silently skipped).
        no_perf = {k: v for k, v in self.split.items() if not k.startswith(audit.PERF_ARCHIVE)}
        with self.assertRaisesRegex(ValueError, "performance archive deleted"):
            self.validate(no_perf, self.split)
        # Deleting a single daily file fails.
        missing_one = {k: v for k, v in self.split.items() if k != self.POLD}
        with self.assertRaisesRegex(ValueError, "missing imported performance files"):
            self.validate(missing_one, self.split)
        # Deleting or renaming a post-split daily file fails.
        with_next = {**self.split, self.PNEXT: perf_entry(25)}
        with self.assertRaisesRegex(ValueError, "committed bytes lost"):
            self.validate(self.split, with_next, date(2026, 12, 25))
        renamed = {**self.split, audit.PERF_ARCHIVE + "2026/12/26.md": perf_entry(26)}
        with self.assertRaisesRegex(ValueError, "committed bytes lost"):
            self.validate(renamed, with_next, date(2026, 12, 26))
        # Unexpected non-daily file under docs/performance/.
        extra = {**self.split, audit.PERF_ARCHIVE + "INDEX.md": b"# Index\n"}
        with self.assertRaisesRegex(ValueError, "unexpected performance archive"):
            self.validate(extra, self.split)

    def test_front_page_dated_entry_rejected(self):
        bad_front = {**self.split, audit.PERF_FRONT: self.FRONT + b"\n" + perf_entry(24)}
        with self.assertRaisesRegex(ValueError, "dated entry added to docs/PERFORMANCE.md"):
            self.validate(bad_front, self.split)

    def test_home_path_in_new_entry_rejected(self):
        bad = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24, "Bad", "cd /home/alice/repo")}
        with self.assertRaisesRegex(ValueError, "home path"):
            self.validate(bad, self.split)

    def test_dates_headings_and_duplicates(self):
        # Backdated edit to older day.
        older = {**self.split, self.POLD: self.split[self.POLD] + b"\n" + perf_entry(10)}
        with self.assertRaisesRegex(ValueError, "older day changed"):
            self.validate(older, self.split)
        # Backdated creation before floor.
        back = {**self.split, audit.PERF_ARCHIVE + "2026/12/01.md": perf_entry(1)}
        with self.assertRaisesRegex(ValueError, "backdated entry"):
            self.validate(back, self.split)
        # Future date.
        future = {**self.split, self.PNEXT: perf_entry(25)}
        with self.assertRaisesRegex(ValueError, "future entry"):
            self.validate(future, self.split, TOMORROW)
        # Heading date / file mismatch.
        mismatch = {**self.split, self.PNEXT: perf_entry(24)}
        with self.assertRaisesRegex(ValueError, "invalid or out-of-order entry"):
            self.validate(mismatch, self.split, date(2026, 12, 25))
        # Malformed new heading (missing em-dash title).
        malformed = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n## 2026-12-24, Test (fixture)\n\nBody.\n"}
        with self.assertRaisesRegex(ValueError, "invalid or out-of-order entry"):
            self.validate(malformed, self.split)
        # Duplicate level-two heading within a day.
        dup = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24, "Same") + b"\n" + perf_entry(24, "Same")}
        with self.assertRaisesRegex(ValueError, "duplicate heading"):
            self.validate(dup, self.split)

    def test_post_split_redaction_and_pre_redaction_commits(self):
        rule = (re.compile(rb"private-host-42"), b"<host>", 1)
        with patch.dict(audit.PERF_REDACTIONS, {self.PNEXT: (rule,)}, clear=True):
            # Commit C1 (before redaction): entry with private token added on Dec 25.
            c1 = {**self.split, self.PNEXT: perf_entry(25, "Run one", "Host private-host-42 load 0.5.")}
            self.validate(c1, self.split, date(2026, 12, 25))
            # Commit C2 (still before redaction): later day Dec 26 advances floor past Dec 25.
            p26 = audit.PERF_ARCHIVE + "2026/12/26.md"
            c2 = {**c1, p26: perf_entry(26, "Run two")}
            self.validate(c2, c1, date(2026, 12, 26))
            # Commit R: user-approved redaction applied to older day Dec 25 (< floor).
            r = {**c2, self.PNEXT: c2[self.PNEXT].replace(b"private-host-42", b"<host>", 1)}
            self.validate(r, c2, date(2026, 12, 26))
            # Commit C3 (after redaction): normal append on Dec 26 still passes.
            c3 = {**r, p26: r[p26] + b"\n" + perf_entry(26, "Run three")}
            self.validate(c3, r, date(2026, 12, 26))
            # Un-redacting back to private-host-42 fails.
            unredact = {**r, self.PNEXT: c2[self.PNEXT]}
            with self.assertRaisesRegex(ValueError, "committed bytes lost"):
                self.validate(unredact, r, date(2026, 12, 26))
            # Changing an unrelated byte alongside the redaction fails.
            extra_edit = {**r, self.PNEXT: r[self.PNEXT].replace(b"load 0.5", b"load 0.6")}
            with self.assertRaisesRegex(ValueError, "committed bytes lost"):
                self.validate(extra_edit, c2, date(2026, 12, 26))
            # Piggybacking a backdated append onto an older-day redaction fails.
            piggyback = {**r, self.PNEXT: r[self.PNEXT] + b"\n" + perf_entry(25, "Sneaky")}
            with self.assertRaisesRegex(ValueError, "older day changed"):
                self.validate(piggyback, c2, date(2026, 12, 26))
            # Wrong count in redaction rule fails.
            with patch.dict(audit.PERF_REDACTIONS, {self.PNEXT: ((re.compile(rb"private-host-42"), b"<host>", 2),)}, clear=True):
                with self.assertRaisesRegex(ValueError, "redaction count mismatch"):
                    self.validate(r, c2, date(2026, 12, 26))

    def test_baseline_day_redaction_and_pre_redaction_commits(self):
        # Redacting an imported baseline day must still allow --commit on earlier commits before the redaction.
        target_tok = b"2026-12-10"
        count = self.split[self.POLD].count(target_tok)
        self.assertGreater(count, 0)
        # Pick a unique non-heading token inside Dec 10 body.
        marker = b"discovery allocation counting"
        self.assertEqual(self.split[self.POLD].count(marker), 1)
        rule = (re.compile(re.escape(marker)), b"redacted-phrase", 1)
        with patch.dict(audit.PERF_REDACTIONS, {self.POLD: (rule,)}, clear=True):
            # Earlier commit (the split itself) before redaction still passes!
            self.validate(self.split, self.pre_split, TOMORROW)
            # Another commit before redaction still passes!
            c1 = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24, "Before redaction")}
            self.validate(c1, self.split, TOMORROW)
            # Redaction commit on older baseline day passes!
            r = {**c1, self.POLD: c1[self.POLD].replace(marker, b"redacted-phrase", 1)}
            self.validate(r, c1, TOMORROW)
            # Commit after redaction passes!
            c2 = {**r, self.PDAY: r[self.PDAY] + b"\n" + perf_entry(24, "After redaction")}
            self.validate(c2, r, TOMORROW)
            # Reverting the redaction on a later commit fails!
            reverted = {**r, self.POLD: c1[self.POLD]}
            with self.assertRaisesRegex(ValueError, "redaction reverted"):
                self.validate(reverted, r, TOMORROW)

    def test_same_day_redaction_across_imported_and_later_entries(self):
        # Private text appearing once in the imported part and once in a later
        # appended entry of 2026/12/24.md must pass with count=2 before, at,
        # and after the redaction commit, and reject partial/wrong redactions.
        marker = b"warm desktop cache"
        self.assertEqual(self.split[self.PDAY].count(marker), 1)
        rule = (re.compile(re.escape(marker)), b"redacted-cache", 2)
        with patch.dict(audit.PERF_REDACTIONS, {self.PDAY: (rule,)}, clear=True):
            # Split commit before the second occurrence exists still passes.
            self.validate(self.split, self.pre_split, TOMORROW)
            # Commit C1 appends a second occurrence on 2026/12/24.md before redaction.
            c1 = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24, "Second run", "With warm desktop cache.")}
            self.validate(c1, self.split, TOMORROW)
            # Commit C2 advances floor to Dec 25 before redaction.
            c2 = {**c1, self.PNEXT: perf_entry(25, "Next day")}
            self.validate(c2, c1, date(2026, 12, 25))
            # Redaction commit replaces both occurrences (imported + later) on older day Dec 24.
            r = {**c2, self.PDAY: c2[self.PDAY].replace(marker, b"redacted-cache")}
            self.validate(r, c2, date(2026, 12, 25))
            # Commit after redaction passes.
            c3 = {**r, self.PNEXT: r[self.PNEXT] + b"\n" + perf_entry(25, "Follow-up")}
            self.validate(c3, r, date(2026, 12, 25))
            # Partial redaction (only imported occurrence replaced) fails.
            only_imported = {**c2, self.PDAY: c2[self.PDAY].replace(marker, b"redacted-cache", 1)}
            with self.assertRaisesRegex(ValueError, "committed bytes lost"):
                self.validate(only_imported, c2, date(2026, 12, 25))
            # Partial redaction (only later occurrence replaced) fails.
            head, tail = c2[self.PDAY][:len(self.split[self.PDAY])], c2[self.PDAY][len(self.split[self.PDAY]):]
            only_later = {**c2, self.PDAY: head + tail.replace(marker, b"redacted-cache", 1)}
            with self.assertRaisesRegex(ValueError, "committed bytes lost"):
                self.validate(only_later, c2, date(2026, 12, 25))
            # Wrong count (count=1 when whole file has 2) fails on redaction commit.
            with patch.dict(audit.PERF_REDACTIONS, {self.PDAY: ((re.compile(re.escape(marker)), b"redacted-cache", 1),)}, clear=True):
                with self.assertRaisesRegex(ValueError, "redaction count mismatch"):
                    self.validate(r, c2, date(2026, 12, 25))
            # Reverting the redaction fails.
            with self.assertRaisesRegex(ValueError, "redaction reverted"):
                self.validate(c2, r, date(2026, 12, 25))

    def test_old_audit_links_before_and_after_cutoff(self):
        good_old = b"[xe](../../../PERFORMANCE.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver)"
        missing_old = b"[bad](../../../PERFORMANCE.md#2026-12-24-does-not-exist)"
        # Existing 2026/12/24.md has L909 at cutoff and passes in self.split.
        self.validate(self.split, self.pre_split)
        # Missing heading at cutoff fails.
        rows = self.split[NEXT].split(b"\n")
        rows[908] = missing_old
        bad_at_cutoff = {**self.split, NEXT: b"\n".join(rows)}
        with self.assertRaisesRegex(ValueError, "missing moved performance heading"):
            audit.check_links(bad_at_cutoff, audit.reports(bad_at_cutoff), self.parts, perf_active=True)
        # One line after cutoff on Dec 23 (proves imported 834 lines are counted).
        after_dec23 = {**self.split, DAY: self.split[DAY] + b"\n" + report(23, "After Dec 23 cutoff") + good_old + b"\n"}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(after_dec23, audit.reports(after_dec23), self.parts, perf_active=True)
        # One line after cutoff (appended to 2026/12/24.md) fails.
        after_cutoff = {**self.split, NEXT: self.split[NEXT] + b"\n" + report(24, "After cutoff") + good_old + b"\n"}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(after_cutoff, audit.reports(after_cutoff), self.parts, perf_active=True)
        # Same old-style link on a later day fails.
        p25 = audit.ARCHIVE + "2026/12/25.md"
        later_day = {**self.split, p25: report(25, "Later") + good_old + b"\n"}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(later_day, audit.reports(later_day), self.parts, perf_active=True)
        # Old-style link in INDEX.md or AUDIT.md fails.
        bad_idx = {**self.split, audit.INDEX: self.split[audit.INDEX] + b"\n[xe](../PERFORMANCE.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver)\n"}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(bad_idx, audit.reports(bad_idx), self.parts, perf_active=True)
        bad_reg = {**self.split, audit.REGISTER: self.split[audit.REGISTER] + b"\n[xe](docs/PERFORMANCE.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver)\n"}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(bad_reg, audit.reports(bad_reg), self.parts, perf_active=True)
        # INDEX.md row for baseline line 10941 still pointing to old PERFORMANCE.md#... fails.
        old_idx = {**self.split, audit.INDEX: self.pre_split[audit.INDEX]}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(old_idx, audit.reports(old_idx), self.parts, perf_active=True)

    def test_broken_links_in_front_page_and_daily_files(self):
        bad_front = {**self.split, audit.PERF_FRONT: self.FRONT + b"\n[nope](performance/2026/12/24.md#missing)\n"}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(bad_front, audit.reports(bad_front), self.parts, perf_active=True)
        bad_daily = {**self.split, self.PDAY: self.split[self.PDAY] + b"\n" + perf_entry(24, "Bad link", "See [x](23.md#missing).")}
        with self.assertRaisesRegex(ValueError, "broken link"):
            audit.check_links(bad_daily, audit.reports(bad_daily), self.parts, perf_active=True)


class ChangelogTest(unittest.TestCase):
    """Changelog split, append-only rules and the CHANGELOG.md register."""
    LDAY = audit.LOG_ARCHIVE + "2026/12/24.md"
    LNEXT = audit.LOG_ARCHIVE + "2026/12/25.md"
    LOLD = audit.LOG_ARCHIVE + "2026/12/10.md"
    XMAS = date(2026, 12, 25)

    @classmethod
    def setUpClass(cls):
        cls.orig = audit.git("show", audit.LOG_BASE + ":" + audit.LOG_FRONT)
        cls.parts = audit.split_changelog(cls.orig)
        cls.parent = {audit.LOG_FRONT: cls.orig}
        cls.split = cls.register(cls.parts)

    @staticmethod
    def register(daily, day="2026-12-24", unfinished=""):
        """Daily files with a register that fits them."""
        catalog = audit.reports(daily, audit.LOG_DAY)
        counts = audit.Counter(key.split("#")[0] for key in catalog)
        titles = {key: audit.HEADING.fullmatch(lines[n-1]) for key, (n, _, lines) in catalog.items()}
        recent = "".join(f"| [{titles[key][1]} · {titles[key][3]}]({key}) | Done. |\n"
                         for key in list(reversed(catalog))[:audit.LOG_RECENT])
        calendar = "".join(f"| [{p[-13:-3].replace('/', '-')}]({p}) | {counts[p]} | Work. |\n"
                           for p in reversed(counts))
        text = (f"# Changelog\n\nLast updated {day}\n\n"
                f"## Unfinished work\n\n| Entry | What's left |\n| --- | --- |\n{unfinished}\n"
                f"## Recent sessions\n\n| Entry | Outcome |\n| --- | --- |\n{recent}\n"
                f"## Days\n\n| Day | Entries | What happened |\n| --- | ---: | --- |\n{calendar}")
        return {**daily, audit.LOG_FRONT: text.encode()}

    def check(self, files, previous=None, day=XMAS):
        return audit.check_changelog(files, previous or self.split, day, self.parts)

    def fails(self, why, files, previous=None, day=XMAS):
        with self.assertRaisesRegex(ValueError, why):
            self.check(files, previous, day)

    def edit(self, old, new):
        self.assertIn(old, self.split[audit.LOG_FRONT])
        return {**self.split, audit.LOG_FRONT: self.split[audit.LOG_FRONT].replace(old, new, 1)}

    def test_split_keeps_every_entry(self):
        entries = self.orig.decode().split("\n## ")[1:]
        moved = [entry for path in sorted(self.parts, reverse=True)
                 for entry in reversed(("\n" + self.parts[path].decode()).split("\n## ")[1:])]
        self.assertEqual(len(moved), 560)
        self.assertEqual([entry.rstrip("\n") for entry in entries],
                         [entry.rstrip("\n").replace("](../../../../", "](") for entry in moved])

    def test_split_commit(self):
        self.assertEqual(self.check(self.split, self.parent), 560)
        self.fails("unsplit parent", self.split, {audit.LOG_FRONT: self.orig + b"\n"})
        self.fails("changelog archive deleted", {audit.LOG_FRONT: self.orig})

    def test_appends(self):
        same = {**self.parts, self.LDAY: self.parts[self.LDAY] + b"\n" + perf_entry(24)}
        self.assertEqual(self.check(self.register(same)), 561)
        later = {**self.parts, self.LNEXT: perf_entry(25)}
        self.assertEqual(self.check(self.register(later, "2026-12-25")), 561)
        self.fails("future entry", self.register(later), day=TOMORROW)

    def test_old_entries_are_protected(self):
        changed = {**self.parts, self.LOLD: b"!" + self.parts[self.LOLD][1:]}
        self.fails("imported changelog bytes", {**self.split, **changed})
        older = {**self.split, self.LOLD: self.parts[self.LOLD] + b"\n" + perf_entry(10)}
        self.fails("older day changed", older)
        # Prepending, as in the old single file, is refused.
        top = {**self.split, self.LDAY: perf_entry(24) + b"\n" + self.parts[self.LDAY]}
        self.fails("imported changelog bytes", top)
        committed = self.register({**self.parts, self.LNEXT: perf_entry(25)}, "2026-12-25")
        self.fails("committed bytes lost", {**committed, self.LNEXT: perf_entry(25, "Other")}, committed)

    def test_entry_on_the_front_page(self):
        front = self.split[audit.LOG_FRONT] + b"\n" + perf_entry(24)
        self.fails("dated entry added to CHANGELOG.md", {**self.split, audit.LOG_FRONT: front})

    def test_register_follows_the_entries(self):
        later = {**self.parts, self.LNEXT: perf_entry(25)}
        self.fails("wrong changelog date", {**self.split, **later})
        dated = self.edit(b"updated 2026-12-24", b"updated 2026-12-25")
        self.fails("stale recent session", {**dated, **later})
        self.fails("wrong changelog date", self.edit(b"updated 2026-12-24", b"updated 2026-12-26"))
        self.fails("stale changelog days", self.edit(b"| 53 |", b"| 52 |"))
        self.fails("stale recent session", self.edit("· Performance log split audited".encode(), "· Other".encode()))
        self.fails("home path in CHANGELOG.md", self.edit(b"| Done. |", b"| See /home/alice/x. |"))
        self.fails("day without a summary", self.edit(b"| 53 | Work. |", b"| 53 |  |"))

    def test_unfinished_work(self):
        key = next(reversed(audit.reports(self.parts, audit.LOG_DAY)))
        self.check(self.register(self.parts, unfinished=f"| [Entry]({key}) | Commit it. |\n"))
        self.fails("bad unfinished", self.register(self.parts, unfinished=f"| [Entry]({key}) |  |\n"))
        self.fails("bad unfinished", self.register(self.parts, unfinished=f"| [Entry]({key}x) | Commit it. |\n"))

    def test_links(self):
        parts = audit.split(audit.git("show", audit.BASE + ":AUDIT.md"))
        base = {**SNAPSHOT(audit.LOG_BASE), **self.split}
        catalog = audit.reports(base)

        def links(files):
            with patch.object(audit, "snapshot", side_effect=lambda view, names: SNAPSHOT(audit.LOG_BASE, names)):
                audit.check_links(files, catalog, parts, perf_active=True, log_active=True)
        links(base)
        for path, link in ((audit.LOG_FRONT, b"docs/changelog/2026/12/24.md#missing"),
                           (self.LDAY, b"23.md#missing"), (self.LDAY, b"AUDIT.md")):
            with self.assertRaisesRegex(ValueError, "broken link|missing target"):
                links({**base, path: base[path] + b"\n[x](" + link + b")\n"})


class PlanTest(unittest.TestCase):
    """One status note in PLAN.md and an archive of the earlier ones that stays as it is."""
    ARCHIVE = b"# Earlier status notes\n\n**Old, 2026-12-02 (Test).** Done.\n"
    TOP = "# Plan\n\n## Status\n\n"
    NOTE = "**Now, 2026-12-25 (Test).** [Findings](AUDIT.md).\nNothing waits.\n"
    REST = "\n### Claims\n\n| Area | Claimed by |\n| --- | --- |\n\n## Decisions\n\n1. One.\n\n**Bold.**\n"

    def setUp(self):
        digest = patch.object(audit, "STATUS_DIGEST", audit.sha256(self.ARCHIVE).hexdigest())
        digest.start()
        self.addCleanup(digest.stop)

    def files(self, note=NOTE, **changes):
        return {audit.STATUS: self.ARCHIVE, audit.PLAN: (self.TOP + note + self.REST).encode(), **changes}

    def fails(self, why, files):
        with self.assertRaisesRegex(ValueError, why):
            audit.check_plan(files)

    def test_one_note(self):
        audit.check_plan(self.files())
        audit.check_plan(self.files(self.NOTE + "\nA second paragraph.\n"))
        # Bold text at the start of a later line isn't another note.
        audit.check_plan(self.files(self.NOTE + "**#1** is fixed.\n\n**The user agreed on 2026-12-25,** too.\n"))
        audit.check_plan(self.files("**A title that\nwraps, 2026-12-25 (Test,\nModel).** Text.\n"))

    def test_every_archived_note_is_recognized(self):
        notes = SNAPSHOT(None, [audit.STATUS])[audit.STATUS].decode().split("\n---\n\n", 1)[1]
        self.assertEqual(len(audit.NOTE.findall(notes)), 506)

    def test_notes_that_pile_up(self):
        why = "needs one status note"
        self.fails(why, self.files(self.NOTE + "\n" + self.NOTE))
        self.fails(why, self.files(self.NOTE + "\n### Earlier status (historical)\n"))
        self.fails(why, self.files(self.NOTE + "line\n" * audit.STATUS_LINES))
        self.fails(why, self.files(""))
        self.fails(why, self.files("No heading.\n"))
        # Also after the Claims table and in other sections.
        plan = self.files()[audit.PLAN]
        for place in (b"## Decisions\n", b"**Bold.**\n"):
            old = plan.replace(place, b"**Old, 2026-12-24 (Test).** Done.\n\n" + place)
            self.fails(why, self.files(**{audit.PLAN: old}))
        for text in (b"### Earlier status (historical)\n\n", b"Some older text.\n\n"):
            self.fails("only the Claims table",
                       self.files(**{audit.PLAN: plan.replace(b"## Decisions\n", text + b"## Decisions\n")}))

    def test_sections(self):
        self.fails("Status section", self.files(**{audit.PLAN: b"# Plan\n"}))
        self.fails("Claims", self.files(**{audit.PLAN: (self.TOP + self.NOTE).encode()}))
        self.fails("home path", self.files(self.NOTE + "/home/alice/x\n"))

    def test_archive(self):
        self.fails("changed", self.files(**{audit.STATUS: self.ARCHIVE + b"\n**New.**\n"}))
        self.fails("missing docs/STATUS", {audit.PLAN: self.files()[audit.PLAN]})
        self.fails("missing PLAN", {audit.STATUS: self.ARCHIVE})

    def test_deleted_archive_is_not_skipped(self):
        with (patch.object(audit, "check_history"), patch.object(audit, "has_perf", return_value=False),
              patch.object(audit, "has_log", return_value=False)):
            with self.assertRaisesRegex(ValueError, "missing docs/STATUS"):
                audit.validate({audit.PLAN: b""}, self.files(), date(2026, 12, 25), {})

    def test_links(self):
        parts = audit.split(audit.git("show", audit.BASE + ":AUDIT.md"))
        base = {**SNAPSHOT(audit.PERF_BASE), **self.files()}
        catalog = audit.reports(base)

        def links(files):
            with patch.object(audit, "snapshot", side_effect=lambda view, names: SNAPSHOT(audit.PERF_BASE, names)):
                audit.check_links(files, catalog, parts, plan_active=True)
        links(base)
        links({**base, audit.STATUS: self.ARCHIVE + b"[x](../build/gone.html)\n"})
        for path, link in ((audit.PLAN, b"NOPE.md"), (audit.PLAN, b"#nope"), (audit.PLAN, b"build/gone.html"),
                           (audit.STATUS, b"NOPE.md")):
            with self.assertRaisesRegex(ValueError, "broken link|missing target"):
                links({**base, path: base[path] + b"\n[x](" + link + b")\n"})


if __name__ == "__main__":
    unittest.main()
