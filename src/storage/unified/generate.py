"""Compile reviewed bindings against the unmodified course dictionary."""
import csv
import hashlib
import json
from pathlib import Path

base = Path(__file__).resolve().parent
spec = base / "spec"
for line in (spec / "SHA256SUMS").read_text().splitlines():
    digest, filename = line.split()
    assert hashlib.sha256((spec / filename).read_bytes()).hexdigest() == digest, filename
with (spec / "fields.csv").open(encoding="utf-8-sig") as stream:
    public = {(r["scale_code"], r["field_code"]): r for r in csv.DictReader(stream)}
assert len(public) == 943
codes = dict(zip("SCD SCDQ9 HAMD17 HAMA GDS AVLTH EHI ADASCOG".split(),
                 "baseline_profile scd_q9 hamd17 hama14 gds15 avlt handedness adas_cog".split()))
moca = dict(zip("1 3-2 5 7-1 8-2 10-1 10-2 T01 T02 S01".split(),
                "executive_score fluency_score calculation_score delayed_score visual_score attention_white_score attention_black_score timing.started_at timing.ended_at total_score".split()))
groups = {"4": ("orientation_correct", "time year month weekday place city"),
          "6": ("abstraction_correct", "transport instruments direction"),
          "9": ("naming_correct", "zebra peacock tiger butterfly")}
cdr = dict(zip("1 2 3 4 5 6 GLOBAL SB".split(),
               "memory_level orientation_level judgment_level community_level home_level care_level global_cdr cdr_sb".split()))
psqi = dict(zip("1 2 3 4 FACTOR_A FACTOR_B FACTOR_C FACTOR_D FACTOR_E FACTOR_F FACTOR_G S01".split(),
                "q1 q2 q3 q4 sleep_quality_score sleep_latency_score sleep_duration_score sleep_efficiency_score sleep_disturbances_score sleeping_medication_score daytime_dysfunction_score total_score".split()))

def binding(code, key):
    scale = codes.get(code, code.lower())
    if code == "SCD":
        if key.startswith("D"):
            return binding("SCDQ9", key)
        if key.startswith("F9"):
            return binding("HAMD17", key)
        if key in ("J01","K01"):
            return "exam_diagnosis", {"J01":"j","K01":"k_date"}[key], ""
        if key in ("A3","B13") or key.startswith(("P","WX","SIGN")):
            return scale, "", "private"
        if key in ("C3.2.1","C3.3.1","C3.4.1","C3.5.1"):
            return scale, key[:4].lower().replace(".","_")+"_freq", ""
        return scale, key.lower().replace(".", "_"), ""
    if code == "MOCAB":
        if key in moca:
            return scale, moca[key], ""
        group, pos = key.split("-")
        target, options = groups[group]
        return scale, target, options.split()[int(pos)-1]
    if code == "SCDQ9":
        return scale, "total" if key=="D_SCORE" else f"q{int(key[1:])}", ""
    if code in ("HAMD17","HAMA","MMSE"):
        return scale, "total" if key in ("S01","F9_SCORE") else f"score_{int(key.split('.')[1]):02}", ""
    if key == "S01" and code in ("GDS","FAQ","BNT","RBDSQ","MES","ADASCOG"):
        return scale, "total_score" if code in ("RBDSQ","MES","ADASCOG") else "total", ""
    if code == "NPI":
        index, part = key.split(".")
        return scale, f"symptoms[q{index}].{part}", ""
    if code in ("GDS","ADASCOG"):
        return scale, f"q{key}_score", ""
    if code in ("FAQ","ECOG") and key.isdigit():
        return scale, "q"+key, ""
    if code=="ESS" and key.isdigit():
        return scale, f"situations[q{key}].response", ""
    if code in ("AVLTH","MES") and key.startswith("N") and key!="N7":
        if key in ("C3.2.1","C3.3.1","C3.4.1","C3.5.1"):
            return scale, key[:4].lower().replace(".","_")+"_freq", ""
        return scale, key.lower()+("_correct" if code=="AVLTH" else "_score"), ""
    tables = {"EHI":{"S01":"laterality_index"},"CDR":cdr,"PSQI":psqi,"VFT":{"COUNT":"correct_count"},
              "STT":{"A_SECONDS":"a_test_elapsed","B_SECONDS":"b_test_elapsed"}}
    return scale, tables.get(code,{}).get(key,""), ""

rules = {}
rows = []
for path in sorted((base.parent/"scales").glob("*.json")):
    data = json.loads(path.read_text(encoding="utf-8-sig"))
    code = data["scaleCode"]
    rules[code] = []
    expanded = []
    for field in data["fields"]:
        if "parts" in field:
            for part, label in field["parts"].items():
                expanded.append(dict(field, part=part, label=field["label"]+" / "+label))
        else:
            expanded.append(field)
    for field in expanded:
        key = field["id"]
        scale, target, option = binding(code,key)
        part = field.get("part","")
        if part:
            target += ("_" if key=="C2.1" else ".")+part
        row = public.get((scale,target),{})
        reason = ""
        if option=="private":
            reason = "隐私或本地管理信息"
        elif not row:
            reason = "需确认原始回答与评分对应关系或单位"
        elif row["value_type"] in ("text","texts"):
            reason = "自由文本待脱敏"
        elif field["type"]=="choice" and not set(field["options"]) <= {x[0] for x in json.loads(row["options"] or "[]")}:
            reason = "选项编码需核对"
        if not reason:
            rule = {k:row[k] for k in ("field_code","purpose","value_type","minimum","maximum","decimals","core")}
            rule.update(part=part,key=key,scale=scale,member=option,options=json.loads(row["options"] or "[]"))
            rules[code].append(rule)
        rows.append([code,key,field["label"],field["type"],field.get("sourceOptions",""),scale,target,
                     *[row.get(k,"") for k in ("label","value_type","options","unit","minimum","maximum","decimals","purpose")],
                     part or option or ("小时乘3600，非整秒保留本地" if scale=="psqi" and key=="4" else "补秒" if field["type"]=="time" else "按公共类型校验" if not reason else ""),
                     "仅本地" if reason else "已配置",reason, "是" if option=="private" else "否"])
with (base.parents[2]/"docs/量表字段映射清单.csv").open("w",encoding="utf-8-sig",newline="") as out:
    writer = csv.writer(out)
    writer.writerow("本地量表 题号 原题 类型 原选项 公共表 公共字段 公共题目 公共类型 公共选项 单位 下限 上限 精度 用途 转换或数组成员 状态 原因 敏感".split())
    writer.writerows(rows)
(base/"rules.json").write_text(json.dumps(rules,ensure_ascii=False,indent=2),encoding="utf8")
print(len(rows), {k:len(v) for k,v in rules.items()})
