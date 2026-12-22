BEGIN;

INSERT INTO scale_response
    (hospital_id, response_id, patient_id, scale_code,
     assessment_date, revision)
VALUES
    ('hospital_a', 'r01', 'p01', 'mocab', '2026-12-01', 1),
    ('hospital_a', 'r02', 'p01', 'ecog', '2026-12-01', 1),
    ('hospital_b', 'r01', 'p01', 'vft', '2026-12-01', 1);

INSERT INTO scale_result
    (hospital_id, response_id, field_code, occurrence_key,
     purpose, value_type, value, answer_state, option_code)
VALUES
    ('hospital_a', 'r01', 'executive_score', 'default', 'response', 'number', '0', 'answered', NULL),
    ('hospital_a', 'r01', 'abstraction_correct', 'default', 'response', 'choices', '["transport","direction"]', 'answered', NULL),
    ('hospital_a', 'r01', 'abstraction_score', 'default', 'derived', 'number', '2', 'answered', NULL),
    ('hospital_a', 'r01', 'timing.elapsed', 'default', 'response', 'duration', '780', 'answered', NULL),
    ('hospital_a', 'r02', 'q1', 'default', 'response', 'choice', NULL, 'na', 'NA'),
    ('hospital_a', 'r02', 'q2', 'default', 'response', 'choice', '"1"', 'answered', NULL),
    ('hospital_b', 'r01', 'animals[seconds_01_15].words', 'default', 'response', 'texts', '["猫","狗","猫"]', 'answered', NULL),
    ('hospital_b', 'r01', 'animals[seconds_16_30].words', 'default', 'response', 'texts', '["马"]', 'answered', NULL),
    ('hospital_b', 'r01', 'animals[seconds_31_45].words', 'default', 'response', 'texts', '[]', 'answered', NULL),
    ('hospital_b', 'r01', 'animals[seconds_46_60].words', 'default', 'response', 'texts', '[]', 'answered', NULL),
    ('hospital_b', 'r01', 'correct_count', 'default', 'rating', 'number', '3', 'answered', NULL);

SELECT sheet.hospital_id, sheet.response_id, sheet.scale_code, sheet.revision, COUNT(*) AS result_count
FROM scale_response AS sheet
JOIN scale_result AS result USING (hospital_id, response_id)
GROUP BY sheet.hospital_id, sheet.response_id, sheet.scale_code, sheet.revision
ORDER BY sheet.hospital_id, sheet.response_id;

UPDATE scale_response SET revision = 2
WHERE hospital_id = 'hospital_a' AND response_id = 'r01' AND revision = 1;

DELETE FROM scale_result
WHERE hospital_id = 'hospital_a' AND response_id = 'r01';

INSERT INTO scale_result
    (hospital_id, response_id, field_code, purpose, value_type, value, answer_state)
VALUES
    ('hospital_a', 'r01', 'executive_score', 'response', 'number', '1', 'answered'),
    ('hospital_a', 'r01', 'abstraction_correct', 'response', 'choices', NULL, 'not_tested');

DELETE FROM scale_response
WHERE hospital_id = 'hospital_a' AND response_id = 'r02' AND revision = 1;

SELECT sheet.hospital_id, sheet.response_id, sheet.scale_code, sheet.revision, COUNT(*) AS result_count
FROM scale_response AS sheet
JOIN scale_result AS result USING (hospital_id, response_id)
GROUP BY sheet.hospital_id, sheet.response_id, sheet.scale_code, sheet.revision
ORDER BY sheet.hospital_id, sheet.response_id;

SELECT COUNT(*) AS remaining_details FROM scale_result;

ROLLBACK;
