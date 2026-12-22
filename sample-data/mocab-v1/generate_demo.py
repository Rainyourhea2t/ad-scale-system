"""Generate deterministic, fictional JSON fixtures. Python 3 standard library only."""
import copy
import json
from pathlib import Path
import uuid


def generate(repo, destination):
    fields = json.loads((repo / "src/storage/scales/mocab-1.0.json").read_text(encoding="utf-8"))["fields"]
    namespace = uuid.UUID("48df900c-a25c-43c2-993a-c37d0e082bc5")
    hospital_names = ["星禾康宁医院", "澄川康复医院"]
    patient_names = ["陈建国", "刘秀兰", "王志明", "张国强", "赵淑芬",
                     "陈建国", "周德安", "吴桂芳", "郑文华", "许志远"]
    hospitals = [{"hospitalId": f"SIM-H{i+1:03}", "name": name}
                 for i, name in enumerate(hospital_names)]
    patients, records = [], []
    for i in range(10):
        patients.append({
            "patientId": str(uuid.uuid5(namespace, f"patient-{i+1}")),
            "hospitalId": hospitals[i // 5]["hospitalId"],
            "localPatientNo": f"{i % 5 + 1:04}",
            "name": patient_names[i],
            "sex": ["Male", "Female", "Unknown"][i % 3],
            "birthDate": None if i == 9 else f"{1944 + i*3}-05-12",
            "createdAt": "2026-10-01T00:00:00.000Z",
            "updatedAt": "2026-10-01T00:00:00.000Z",
        })
    for i in range(20):
        patient = patients[i % 10]
        draft = i >= 15
        answers = {}
        for n, field in enumerate(fields):
            key = field["id"]
            if key == "S01":
                answers[key] = None  # Optional manually entered total, deliberately not calculated.
            elif key in ("T01", "T02"):
                answers[key] = None if draft else ("09:00" if key == "T01" else "09:20")
            elif draft:
                answers[key] = 0 if key == "1" else None
            else:
                answers[key] = (i+n) % (int(field["maximum"])+1)
        date = f"2026-11-{i+1:02}"
        records.append({
            "assessmentId": str(uuid.uuid5(namespace, f"assessment-{i+1}")),
            "patientId": patient["patientId"],
            "hospitalId": patient["hospitalId"] if i < 10 else hospitals[1-(i%10)//5]["hospitalId"],
            "scaleCode": "MOCAB", "scaleVersion": "1.0",
            "assessmentDate": None if draft else date,
            "status": "Draft" if draft else "Submitted", "answers": answers,
            "createdAt": date + "T01:00:00.000Z", "updatedAt": date + "T01:30:00.000Z",
        })
    normal = {"schemaVersion": 1, "hospitals": hospitals, "patients": patients, "assessments": records}
    conflict = {"schemaVersion": 1, "hospitals": [copy.deepcopy(hospitals[0]),
        {"hospitalId": "SIM-H003", "name": "云溪康复医院"}],
        "patients": [copy.deepcopy(patients[0])], "assessments": []}
    conflict["patients"][0]["name"] = "陈建华"
    invalid = {"schemaVersion": 1, "hospitals": [copy.deepcopy(hospitals[0])],
        "patients": [copy.deepcopy(patients[0])], "assessments": [copy.deepcopy(records[0])]}
    invalid["assessments"][0]["answers"]["1"] = 99
    destination.mkdir(parents=True, exist_ok=True)
    for name, content in (("mocab-demo-v1.json", normal),
                          ("negative-cases/conflicting-patient.json", conflict),
                          ("negative-cases/invalid-score.json", invalid)):
        path = destination / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(content, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("Generated fictional data: 2 hospitals, 10 patients, 20 assessments (15 submitted / 5 draft)")


if __name__ == "__main__":
    repo = Path(__file__).resolve().parents[2]
    generate(repo, Path(__file__).resolve().parent)
