"""Compare the retained legacy A form to the integrated shared definition."""
from pathlib import Path
import csv,json,re

root=Path(__file__).resolve().parents[1]
source=(root/"src/pages/assessmentpage.cpp").read_text(encoding="utf8")
fields=json.loads((root/"src/storage/scales/scd-1.0.json").read_text(encoding="utf8"))["fields"]
pattern=r'\{QStringLiteral\("([^"]+)"\),\s*QStringLiteral\("([^"]+)"\),\s*QStringLiteral\("(数字|文本|日期|单选)"\),\s*(.*?)\s*,\s*(true|false),\s*([\d.-]+),\s*([\d.-]+),\s*(\d+)\}'
legacy={row[0]:row[1:] for row in re.findall(pattern,source,re.S)}
print("parsed",len(legacy),"shared",len(fields))
with (root/"docs/SCD界面对照.csv").open("w",encoding="utf-8-sig",newline="") as out:
    w=csv.writer(out)
    w.writerow("题号 原界面 共享定义 原类型 新类型 原必填 新必填 原编码 新编码 原下限 原上限 原精度 新下限 新上限 新精度 选项与单位 条件 差异".split())
    for f in fields:
        key=f["id"]
        a=legacy.get(key)
        label,kind,choices,required,lo,hi,digits=a or [""]*7
        options=re.findall(r',\s*QStringLiteral\("([^"]+)"\)\s*\}',choices)
        diff=[]
        if not a:
            diff.append("原页面缺失")
        else:
            if {"数字":"number","日期":"date","文本":"text","单选":"choice"}[kind]!=f["type"]: diff.append("类型")
            if (required=="true")!=f["required"]: diff.append("必填")
            if options!=f.get("options",[]): diff.append("选项")
            if label!=f["label"]: diff.append("题干或单位文字")
            if kind=="数字" and (float(lo),float(hi),int(digits))!=(f.get("minimum"),f.get("maximum"),0 if f.get("integer") else f.get("decimals")): diff.append("范围或精度")
        w.writerow([key,label,f["label"],kind,f["type"],required,f["required"],options,f.get("options",[]),lo,hi,digits,
                    f.get("minimum"),f.get("maximum"),0 if f.get("integer") else f.get("decimals"),f.get("sourceOptions"),f.get("applicableWhen"),"、".join(diff)])
print("missing", [f["id"] for f in fields if f["id"] not in legacy])
