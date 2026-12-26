#!/usr/bin/env python3
"""Check that the packaged program reads the text in pictures: open a document with a picture
and wait until the text of the picture is in the file.

Usage: ci_read_pictures.py PROGRAM
"""

from contextlib import closing
from pathlib import Path
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time

WAIT_SECONDS = 60
TESTS_DIR = Path(__file__).resolve().parent.parent / "tests"


def main(program):
    picture = next(TESTS_DIR.glob("data_*/ocr_test_hello.png")).read_bytes()
    folder = Path(tempfile.mkdtemp())
    try:
        document = folder / "pictures.ctbx"
        shutil.copyfile(TESTS_DIR / "reference" / "saved_by_docmodel.ctbx", document)
        with closing(sqlite3.connect(document)) as db:
            node_id, offset = db.execute(
                "SELECT node_id, offset FROM image WHERE png IS NOT NULL AND filename = '' ORDER BY node_id, offset"
            ).fetchone()
            db.execute(
                "UPDATE image SET png = ?, ocr_text = '', ocr_boxes = '' WHERE node_id = ? AND offset = ?",
                (picture, node_id, offset),
            )
            db.commit()

        app = subprocess.Popen([program, str(document)])
        try:
            text = ""
            end = time.monotonic() + WAIT_SECONDS
            while not text and time.monotonic() < end:
                time.sleep(1)
                if app.poll() is not None:
                    sys.exit(f"The program ended with exit code {app.returncode}")
                with closing(sqlite3.connect(document, timeout=10)) as db:
                    text = db.execute(
                        "SELECT ocr_text FROM image WHERE node_id = ? AND offset = ?", (node_id, offset)
                    ).fetchone()[0]
        finally:
            app.kill()
            app.wait()
    finally:
        # Windows can still hold a file of the program that ended
        shutil.rmtree(folder, ignore_errors=True)
    if "hello" not in text.lower():
        sys.exit(f"The program did not read the picture, the text is {text!r}")
    print(f"The program read the picture: {text!r}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: ci_read_pictures.py PROGRAM")
    main(sys.argv[1])
