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
        if key=="P05":
            return scale, "start_date", ""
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
        return scale, key.lower()+("_correct" if code=="AVLTH" else "_score"), ""
    if code=="EHI" and key.startswith("F11."):
        movements="write draw throw scissors brush knife spoon comb match lid".split()
        target=movements[int(key.split(".")[1])-1]
        return scale, f"movements[{target}].hand", ""
    if code=="RBDSQ":
        return scale, "q"+key.replace(".","_"), ""
    if code=="MES":
        if key.startswith("5."):
            _,index,side=key.split(".")
            movement="touch scissors tube cross fist".split()[int(index)-1]
            return scale, movement+("_right_score" if side=="R" else "_left_score"), ""
        return scale, {"2":"kitchen_score","3":"conflict_score","4":"short_score",
                       "6":"stop_score","7":"long_score"}[key], ""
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
        if field["type"]=="number" and row.get("value_type")=="number" and scale!="baseline_profile":
            for bound in ("minimum","maximum"):
                if row[bound] and field.get(bound)!=float(row[bound]):
                    raise ValueError((code,key,bound,row[bound]))
            digits=0 if field.get("integer") else field.get("decimals")
            if row["decimals"] and digits!=int(row["decimals"]):
                raise ValueError((code,key,"precision",row["decimals"]))
        reason = ""
        if option=="private":
            reason = "隐私或本地管理信息"
        elif not row:
            reason = {"BNT":"条目分不能反推首次原答、提示后原答或再认",
                      "AVLTH":"N7 合计无法分解成左右栏正确数",
                      "ECOG":"平均分不能替代项目分之和",
                      "ESS":"字典只提供八个情境的作答字段"}[code]
        elif row["value_type"] in ("text","texts"):
            reason = "自由文本待脱敏"
        elif field["type"]=="choice" and not set(field["options"]) <= {x[0] for x in json.loads(row["options"] or "[]")}:
            reason = "选项编码需核对"
        pair = code=="EHI" and key.startswith("F11.")
        if not reason and not (pair and key.endswith(".R")):
            rule = {k:row[k] for k in ("field_code","purpose","value_type","minimum","maximum","decimals","core")}
            rule.update(part=part,key=key,scale=scale,member=option,options=json.loads(row["options"] or "[]"))
            if code in ("ADASCOG","HAMA","MMSE","GDS","MES","NPI","FAQ","ECOG","RBDSQ","ESS","CDR"):
                rule["prompt"]=row["label"]
            if code=="EHI" and pair:
                rule["prompt"]=row["label"].split(" / ")[1]
            rules[code].append(rule)
        rows.append([code,key,field["label"],field["type"],field.get("sourceOptions",""),scale,target,
                     *[row.get(k,"") for k in ("label","value_type","options","unit","minimum","maximum","decimals","purpose")],
                     ("左右手配对 2/0、1/1、0/2" if pair else "") or part or option or ("小时乘3600，非整秒保留本地" if scale=="psqi" and key=="4" else "补秒" if field["type"]=="time" else "按公共类型校验" if not reason else ""),
                     "仅本地" if reason else "已配置",reason, "是" if option=="private" else "否"])
# Optional source fields are sparse so old business packages remain valid.
# Baseline birth date and private free text stay in the local patient snapshot.
coverage = []
for code, bindings in rules.items():
    scales = {r["scale"] for r in bindings}
    covered = {(r["scale"],r["field_code"]) for r in bindings}
    original = len(covered)
    for (scale, target), row in public.items():
        if scale not in scales or (scale,target) in covered:
            continue
        if scale=="baseline_profile" and target in {"a3","cover_diagnosis","b13"}:
            continue
        kind = row["value_type"]
        key = "paper."+scale+"."+target
        options = json.loads(row["options"] or "[]")
        field = dict(id=key, label=row["label"], type={"duration":"number","choices":"multiChoice"}.get(kind,kind),
                     required=False, supplemental=True, source=row["source_page"], sourceNo=row["source_no"])
        if options:
            field.update(options=[v[0] for v in options],labels={v[0]:v[1] for v in options})
        if kind in ("choices","texts"):
            field["allowEmpty"] = row["allow_empty"]=="1"
        if kind in ("number","duration"):
            for bound in ("minimum","maximum","decimals"):
                if row[bound]:
                    field[bound]=float(row[bound])
            if kind=="duration":
                field.update(integer=True, minimum=0,maximum=field.get("maximum",4294967295),sourceOptions="秒")
            field["sourceOptions"]=row["unit"]
        if code=="BNT":
            field["after"]=str(int(target.split("item_")[1][:2]))
        if code=="AVLTH" and target in ("n7_left","n7_right"):
            field["after"]="N7"
        if code=="RBDSQ" and target=="q6":
            field["after"]="5"
        rule={k:row[k] for k in ("field_code","purpose","value_type","minimum","maximum","decimals","core")}
        rule.update(key=key,scale=scale,options=options,extra=field)
        bindings.append(rule)
        covered.add((scale,target))
        sensitive=kind in ("text","texts")
        rows.append([code,key,row["label"],field["type"],row["source_page"],scale,target,
                     *[row[k] for k in ("label","value_type","options","unit","minimum","maximum","decimals","purpose")],
                     "人工确认脱敏后共享" if sensitive else "纸表原值", "补录","", "是" if sensitive else "否"])
    if code=="BNT":
        for rule in bindings:
            if rule.get("extra",{}).get("after"):
                rule["extra"]["label"]="第 "+rule["extra"]["after"]+" 项 · "+rule["extra"]["label"]
    coverage.append([code,original,len(covered)-original,len(covered),
                     sum(s in scales for s,t in public),", ".join(sorted(scales)),
                     ", ".join(sorted({public[k]["source_page"] for k in covered}))])
with (base.parents[2]/"docs/21套量表覆盖核对.csv").open("w",encoding="utf-8-sig",newline="") as out:
    writer=csv.writer(out)
    writer.writerow(["量表","原路径数","补录路径数","覆盖路径数","对应字典路径数","公共编码","原表页码"])
    writer.writerows(coverage)
with (base.parents[2]/"docs/量表字段映射清单.csv").open("w",encoding="utf-8-sig",newline="") as out:
    writer = csv.writer(out)
    writer.writerow("本地量表 题号 原题 类型 原选项 公共表 公共字段 公共题目 公共类型 公共选项 单位 下限 上限 精度 用途 转换或数组成员 状态 原因 敏感".split())
    writer.writerows(rows)
(base/"rules.json").write_text(json.dumps(rules,ensure_ascii=False,indent=2),encoding="utf8")
print(len(rows), {k:len(v) for k,v in rules.items()})
