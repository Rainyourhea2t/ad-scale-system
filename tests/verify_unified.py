"""Run the original SQLite checks in a fresh connection to the Qt test copy."""
import sqlite3
import sys
from pathlib import Path

spec = Path(__file__).resolve().parent/"spec"
if not spec.is_dir():
    spec = Path(__file__).resolve().parents[1]/"src/storage/unified/spec"
db = sqlite3.connect(Path(sys.argv[1]).resolve().as_uri()+"?mode=ro",uri=True)
db.execute("PRAGMA foreign_keys=ON")
assert db.execute("PRAGMA foreign_keys").fetchone()==(1,)
tables = {row[0] for row in db.execute("SELECT name FROM sqlite_master WHERE type='table'")}
public = {"scale_response","scale_result"}
if "assessments" not in tables:
    assert tables == public, tables
    assert not db.execute("PRAGMA foreign_key_check").fetchall()
for table in sorted(public if "assessments" not in tables else public | {"patients","assessments"}):
    count = db.execute("SELECT count(*) FROM "+table).fetchone()[0]
    print(table,count)
    assert count>0
print(db.execute("SELECT scale_code,count(*) FROM scale_response GROUP BY scale_code").fetchall())
statement = ""
checks = 0
errors = 0
for line in (spec/"verify-sqlite.sql").read_text(encoding="utf-8-sig").splitlines(True):
    statement += line
    if not sqlite3.complete_statement(statement):
        continue
    cursor = db.execute(statement)
    if cursor.description:
        rows = cursor.fetchall()
        print(statement.split("SELECT '")[-1].split("'")[0][:40],len(rows))
        errors += len(rows)
        checks += 1
    statement = ""
assert checks==9 and errors==0,(checks,errors)
db.close()
