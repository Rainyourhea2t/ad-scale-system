-- 医院表：保存医院编号和名称。
CREATE TABLE IF NOT EXISTS hospitals (
    hospitalId TEXT PRIMARY KEY,
    name TEXT NOT NULL
);
-- 患者表：保存患者基本资料。
CREATE TABLE IF NOT EXISTS patients (
    patientId TEXT PRIMARY KEY NOT NULL,
    hospitalId TEXT NOT NULL,
    localPatientNo TEXT,
    name TEXT NOT NULL CHECK (length(trim(name)) > 0),
    sex TEXT NOT NULL DEFAULT 'Unknown'
        CHECK (sex IN ('Unknown', 'Male', 'Female')),
    birthDate TEXT,
    createdAt TEXT NOT NULL,
    updatedAt TEXT NOT NULL,

    FOREIGN KEY (hospitalId) REFERENCES hospitals(hospitalId)
);

-- 同一家医院内，填写了的患者编号不能重复。
CREATE UNIQUE INDEX IF NOT EXISTS idx_patients_hospital_local_no
ON patients(hospitalId, localPatientNo)
WHERE localPatientNo IS NOT NULL AND localPatientNo <> '';

-- 量表记录表：保存每次评估的基本信息和答案。
CREATE TABLE IF NOT EXISTS assessments (
    assessmentId TEXT PRIMARY KEY NOT NULL,
    patientId TEXT NOT NULL,
    hospitalId TEXT NOT NULL,
    scaleCode TEXT NOT NULL,
    scaleVersion TEXT NOT NULL,
    assessmentDate TEXT,
    status TEXT NOT NULL DEFAULT 'Draft'
        CHECK (status IN ('Draft', 'Submitted')),
    answers TEXT NOT NULL DEFAULT '{}',
    createdAt TEXT NOT NULL,
    updatedAt TEXT NOT NULL,

    FOREIGN KEY (patientId) REFERENCES patients(patientId),
    FOREIGN KEY (hospitalId) REFERENCES hospitals(hospitalId)
);

-- 方便按患者查询其历次量表记录。
CREATE INDEX IF NOT EXISTS idx_assessments_patient
ON assessments(patientId);
-- Local workflow only. Candidate answers never enter scale_response before archival.
CREATE TABLE IF NOT EXISTS visits(
 id TEXT PRIMARY KEY, patient TEXT NOT NULL REFERENCES patients(patientId),
 site TEXT NOT NULL REFERENCES hospitals(hospitalId), day TEXT);
CREATE TABLE IF NOT EXISTS tasks(
 id TEXT PRIMARY KEY, visit TEXT NOT NULL REFERENCES visits(id), kind TEXT NOT NULL,
 state TEXT NOT NULL CHECK(state IN ('open','pending','legacy')), created TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS task_items(
 task TEXT NOT NULL REFERENCES tasks(id), scale TEXT NOT NULL, version TEXT NOT NULL,
 position INTEGER NOT NULL, assessment TEXT UNIQUE REFERENCES assessments(assessmentId),
 answers TEXT NOT NULL DEFAULT '{}', day TEXT, rev INTEGER NOT NULL DEFAULT 0,
 complete INTEGER NOT NULL DEFAULT 0, scroll INTEGER NOT NULL DEFAULT 0,
 PRIMARY KEY(task,scale), UNIQUE(task,position));
CREATE TABLE IF NOT EXISTS task_templates(
 site TEXT REFERENCES hospitals(hospitalId), name TEXT NOT NULL, codes TEXT NOT NULL, PRIMARY KEY(site,name));
CREATE TABLE IF NOT EXISTS audit_events(
 id INTEGER PRIMARY KEY, actor TEXT NOT NULL, at TEXT NOT NULL, target TEXT NOT NULL,
 action TEXT NOT NULL, beforeValue TEXT, afterValue TEXT, reason TEXT);
CREATE TABLE IF NOT EXISTS workflow_version(v INTEGER PRIMARY KEY);

-- Phase 2. Keep the original task state constraint and the public schema intact.
CREATE TABLE IF NOT EXISTS review_events(
 seq INTEGER PRIMARY KEY, task TEXT NOT NULL REFERENCES tasks(id), event TEXT NOT NULL,
 actor TEXT NOT NULL, stamp TEXT NOT NULL, note TEXT, scale TEXT, conditionLabel TEXT);
CREATE INDEX IF NOT EXISTS review_task ON review_events(task,seq);
CREATE TABLE IF NOT EXISTS archived_forms(
 task TEXT NOT NULL REFERENCES tasks(id), edition INTEGER NOT NULL, scale TEXT NOT NULL,
 assessment TEXT NOT NULL REFERENCES assessments(assessmentId), revision INTEGER NOT NULL,
 snapshot TEXT NOT NULL CHECK(json_valid(snapshot)), PRIMARY KEY(task,edition,scale));
CREATE TABLE IF NOT EXISTS followups(
 id TEXT PRIMARY KEY, source TEXT NOT NULL REFERENCES tasks(id), due TEXT NOT NULL,
 owner TEXT NOT NULL, note TEXT, outcome TEXT, visit TEXT UNIQUE REFERENCES visits(id));
CREATE UNIQUE INDEX IF NOT EXISTS followup_once ON followups(source,due) WHERE outcome IS NULL;
