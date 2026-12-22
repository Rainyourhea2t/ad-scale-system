BEGIN;
CREATE TABLE scale_response (
    hospital_id VARCHAR(96) COLLATE "C" NOT NULL,
    response_id VARCHAR(128) COLLATE "C" NOT NULL,
    patient_id VARCHAR(128) COLLATE "C" NOT NULL,
    scale_code VARCHAR(64) COLLATE "C" NOT NULL,
    assessment_date DATE CHECK (assessment_date BETWEEN '1000-01-01' AND '9999-12-31') NOT NULL,
    revision BIGINT NOT NULL CHECK (revision > 0),
    PRIMARY KEY (hospital_id, response_id),
    CHECK (CHAR_LENGTH(hospital_id) BETWEEN 1 AND 96 AND TRIM(hospital_id) = hospital_id),
    CHECK (CHAR_LENGTH(response_id) BETWEEN 1 AND 128 AND TRIM(response_id) = response_id),
    CHECK (CHAR_LENGTH(patient_id) BETWEEN 1 AND 128 AND TRIM(patient_id) = patient_id),
    CHECK (CHAR_LENGTH(scale_code) BETWEEN 1 AND 64 AND TRIM(scale_code) = scale_code)
);

CREATE TABLE scale_result (
    hospital_id VARCHAR(96) COLLATE "C" NOT NULL,
    response_id VARCHAR(128) COLLATE "C" NOT NULL,
    field_code VARCHAR(160) COLLATE "C" NOT NULL,
    occurrence_key VARCHAR(64) COLLATE "C" NOT NULL DEFAULT 'default',
    purpose VARCHAR(16) COLLATE "C" NOT NULL,
    value_type VARCHAR(16) COLLATE "C" NOT NULL,
    value JSONB,
    answer_state VARCHAR(24) COLLATE "C" NOT NULL,
    option_code VARCHAR(128) COLLATE "C",
    PRIMARY KEY (hospital_id, response_id, field_code, occurrence_key),
    FOREIGN KEY (hospital_id, response_id)
        REFERENCES scale_response (hospital_id, response_id) ON DELETE CASCADE,
    CHECK (CHAR_LENGTH(field_code) BETWEEN 1 AND 160 AND TRIM(field_code) = field_code),
    CHECK (occurrence_key = 'default' OR (occurrence_key ~ '^[1-9][0-9]{0,8}$')),
    CHECK (value_type <> 'texts' OR occurrence_key = 'default'),
    CHECK (purpose IN ('response', 'rating', 'derived', 'clinical', 'diagnosis', 'follow_up')),
    CHECK (value_type IN ('number', 'choice', 'choices', 'text', 'texts', 'date', 'time', 'duration')),
    CHECK (answer_state IN (
        'answered', 'blank', 'unknown', 'not_tested', 'not_checked', 'not_obtained',
        'not_applicable', 'na', 'skipped', 'refused', 'unable', 'no_informant', 'informant_refused'
    )),
    CHECK (option_code IS NULL OR (
        answer_state <> 'answered' AND value_type IN ('choice', 'choices') AND CHAR_LENGTH(option_code) BETWEEN 1 AND 128 AND TRIM(option_code) = option_code
    )),
    CHECK ((answer_state = 'answered' AND value IS NOT NULL)
        OR (answer_state <> 'answered' AND value IS NULL)),
    CHECK (value IS NULL OR (
        (value_type = 'number' AND jsonb_typeof(value) = 'number')
        OR (value_type = 'duration' AND jsonb_typeof(value) = 'number' AND value::text ~ '^[0-9]{1,10}$' AND value BETWEEN '0'::jsonb AND '4294967295'::jsonb)
        OR (value_type IN ('choice', 'text', 'date', 'time') AND jsonb_typeof(value) = 'string')
        OR (value_type IN ('choices', 'texts') AND jsonb_typeof(value) = 'array')
    ))
);

CREATE INDEX scale_response_patient_idx ON scale_response (hospital_id, patient_id, assessment_date);
CREATE INDEX scale_response_scale_idx ON scale_response (scale_code, assessment_date);
CREATE INDEX scale_result_field_idx ON scale_result (field_code, answer_state);
COMMIT;
