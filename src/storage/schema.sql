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