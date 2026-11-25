-- 医院表：保存医院编号和名称。
CREATE TABLE IF NOT EXISTS hospitals (
    hospitalId TEXT PRIMARY KEY,
    name TEXT NOT NULL
);
