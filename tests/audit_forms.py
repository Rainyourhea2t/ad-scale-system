"""Read-only comparison of the 21 local forms, public dictionary and source PDF text."""
import csv
import json
import re
import sys
import unicodedata
from pathlib import Path
from pypdf import PdfReader

root = Path(__file__).resolve().parents[1]
storage = root / "src/storage"
rules = json.loads((storage / "unified/rules.json").read_text(encoding="utf8"))
with (storage / "unified/spec/fields.csv").open(encoding="utf-8-sig") as file:
    fields = {(r["scale_code"], r["field_code"]): r for r in csv.DictReader(file)}
assert len(rules) == 21 and len(fields) == 943
source = Path(sys.argv[1])
pages = {}
for title, prefix in [("基线", "1_"), ("CDR", "5."), ("ADAS-Cog", "6.")]:
    pdf = PdfReader(next(source.glob(prefix + "*.pdf")))
    for n, page in enumerate(pdf.pages, 1):
        pages[f"{title} P{n}"] = page.extract_text() or ""

def normal(text):
    return re.sub(r"[\W_]", "", unicodedata.normalize("NFKC", text))

with (root / "docs/量表字段映射清单.csv").open(encoding="utf-8-sig") as file:
    mapping = list(csv.DictReader(file))
used = set()
rows = []
local_count = 0
for code, bindings in rules.items():
    form = json.loads((storage / f"scales/{code.lower()}-1.0.json").read_text(encoding="utf8"))
    labels = {f["id"]: f["label"] for f in form["fields"]}
    assert len(labels) == len(form["fields"]), code
    documented = [row for row in mapping if row["本地量表"] == code]
    assert set(labels) == {row["题号"] for row in documented if row["状态"] != "补录"}, code
    local_count += len(labels)
    assert all(row["原因"] for row in documented if row["状态"] == "仅本地")
    labels.update({b["key"]: b["extra"]["label"] for b in bindings if b.get("extra")})
    for b in bindings:
        used.add((b["scale"], b["field_code"]))
        f = fields[b["scale"], b["field_code"]]
        for key in ["value_type", "purpose", "core", "minimum", "maximum", "decimals"]:
            assert b[key] == f[key], (code, b["key"], key)
        assert b["options"] == json.loads(f["options"] or "[]"), (code, b["key"])
        label = f["label"].split(" / ")[-1]
        hit = len(normal(label)) >= 4 and normal(label) in normal(pages[f["source_page"]])
        rows.append([code, b["key"], labels.get(b["key"], "组合字段，请核对"), f["source_page"],
                     f["source_no"], f["scale_code"], f["field_code"], f["label"],
                     "末级题文命中" if hit else "人工查页", "", ""])
assert len(rows) == 905
if len(sys.argv) > 3:
    with Path(sys.argv[3]).open("w", newline="", encoding="utf-8-sig") as out:
        report = csv.writer(out)
        report.writerow(["公共表", "字段", "题文", "来源", "核心", "绑定状态"])
        for key, field in fields.items():
            state = "有绑定" if key in used else "生成规则排除" if key[0]=="baseline_profile" else "未绑定，需确认范围"
            report.writerow([*key, field["label"], field["source_page"], field["core"], state])
print("local", local_count, "public", len(used), "unbound", len(fields)-len(used))
with Path(sys.argv[2]).open("w", newline="", encoding="utf-8-sig") as out:
    writer = csv.writer(out)
    writer.writerow("量表 本地键 本地题名 原页 题号 公共表 公共字段 公共题名 文本检索 人工结论 备注".split())
    writer.writerows(rows)
print(len(rows), sum(r[-3]=="末级题文命中" for r in rows))
