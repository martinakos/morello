#!/usr/bin/env python3
"""CLI integration test against a disposable copy of an existing document."""

from contextlib import closing
import os
from pathlib import Path
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def plain_text(node_xml):
    return "".join(ET.fromstring(node_xml).itertext())


def check_running_program(executable, document, source_id, env, runtime_dir, run):
    """The command goes to the Morello that is running, and a kill ends it."""
    if sys.platform == "darwin":
        # macOS has one place for this, whatever the environment says
        runtime_dir = Path.home() / "Library" / "Application Support" / "morello"
    start = time.time()
    app = subprocess.Popen([str(executable), "-S", str(document)], env=env,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(200):
            # not a file that another Morello left there
            if any(path.stat().st_mtime > start - 2 for path in runtime_dir.glob("**/instance_2.sock")):
                break
            time.sleep(0.05)
        else:
            raise AssertionError("The program does not listen")
        created = run(document, "-i", source_id, "--duplicate")
        check(created.returncode == 0, f"Duplicate in the running program failed: {created.stderr.strip()}")
        with closing(sqlite3.connect(document)) as db:
            count = db.execute("SELECT COUNT(*) FROM node WHERE node_id = ?", (int(created.stdout),)).fetchone()[0]
        check(count == 1, "The running program did not save the duplicate")
        check(app.poll() is None, "The program ended")
        app.terminate()
        check(app.wait(timeout=10) == 0, "The program does not end when it is killed")
    finally:
        app.kill()
        app.wait()


def main(executable, fixture):
    with tempfile.TemporaryDirectory(prefix="morello-cli-test-") as temp:
        temp = Path(temp)
        document = temp / "test.ctb"
        shutil.copyfile(fixture, document)

        # Neither the configuration of the user nor a Morello that is running
        env = os.environ.copy()
        runtime_dir = temp / "runtime"
        runtime_dir.mkdir(mode=0o700)
        env["XDG_RUNTIME_DIR"] = str(runtime_dir)
        env["XDG_CONFIG_HOME"] = str(temp / "config")
        env["XDG_CACHE_HOME"] = str(temp / "cache")

        def run(*args):
            return subprocess.run(
                [str(executable), "-S", *map(str, args)],
                capture_output=True, text=True, env=env, timeout=60,
                check=False,
            )

        with closing(sqlite3.connect(document)) as db:
            row = db.execute("""
                SELECT n.node_id, n.txt, n.syntax
                FROM node n JOIN children c ON c.node_id = n.node_id
                WHERE c.master_id = 0 AND (n.is_richtxt & 1) = 1
                ORDER BY n.node_id LIMIT 1
            """).fetchone()
            check(row is not None, "Fixture contains no ordinary node")
            source_id, original_text, original_syntax = row
            initial_count = db.execute("SELECT COUNT(*) FROM children").fetchone()[0]

        invalid = run("--duplicate")
        check(invalid.returncode == 2, "Missing --node-id must exit with status 2")
        check(not invalid.stdout, "Invalid command produced stdout")

        newline_name = run(document, "--node-id", source_id, "--duplicate", "--name", "Invalid\nName")
        check(newline_name.returncode == 2, "Newline in --name must exit with status 2")

        empty_name = run(document, "--node-id", source_id, "--duplicate", "--name", "")
        check(empty_name.returncode == 2, "Empty --name must exit with status 2")

        not_found = run(document, "--node-id", source_id + 1000000, "--duplicate")
        check(not_found.returncode == 1, "Unknown node ID must exit with status 1")
        check(not not_found.stdout, "Unknown node ID produced stdout")

        created = run(document, "--node-id", source_id, "--duplicate", "--name", "CLI integration test")
        check(created.returncode == 0, f"Duplicate failed: {created.stderr.strip()}")
        check(re.fullmatch(r"[1-9][0-9]*\n", created.stdout) is not None,
              f"Expected only a numeric ID on stdout; got {created.stdout!r}")
        new_id = int(created.stdout.strip())
        check(new_id != source_id, "Duplicate returned the original node ID")

        # Verify short option -i works equivalently to --node-id
        short_opt = run(document, "-i", source_id, "--duplicate")
        check(short_opt.returncode == 0, f"Duplicate with -i failed: {short_opt.stderr.strip()}")
        check(re.fullmatch(r"[1-9][0-9]*\n", short_opt.stdout) is not None,
              f"Expected numeric ID for -i duplicate; got {short_opt.stdout!r}")

        # Only SQLite documents without encryption are supported
        for extension in (".ctd", ".ctx"):
            other_document = temp / ("other" + extension)
            shutil.copyfile(fixture, other_document)
            refused = run(other_document, "-i", source_id, "--duplicate")
            check(refused.returncode == 2, f"A {extension} document must be rejected with status 2")

        with closing(sqlite3.connect(document)) as db:
            new_row = db.execute("SELECT name, txt, syntax FROM node WHERE node_id = ?", (new_id,)).fetchone()
            check(new_row is not None, "Duplicate was not persisted")
            check(new_row[0] == "CLI integration test", "Duplicate name differs")
            check(plain_text(new_row[1]) == plain_text(original_text), "Duplicate text differs")
            check(new_row[2] == original_syntax, "Duplicate syntax differs")
            check(db.execute("SELECT COUNT(*) FROM children").fetchone()[0] == initial_count + 2,
                  "Unexpected change in node count")
            check(db.execute("PRAGMA quick_check").fetchone()[0] == "ok",
                  "SQLite integrity check failed")

        if os.name == "posix":
            check_running_program(executable, document, source_id, env, runtime_dir, run)

    print("CLI node duplication: OK")


if __name__ == "__main__":
    try:
        if len(sys.argv) == 3:
            main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
        else:
            sys.exit("Usage: test_cli_node_duplicate.py MORELLO_EXECUTABLE TEST_FIXTURE.ctb")
    except (AssertionError, OSError, sqlite3.Error, subprocess.TimeoutExpired) as exc:
        sys.exit(f"CLI node duplication test failed: {exc}")
