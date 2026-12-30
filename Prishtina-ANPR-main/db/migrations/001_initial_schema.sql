PRAGMA foreign_keys = ON;
CREATE TABLE IF NOT EXISTS schema_migrations (version INTEGER PRIMARY KEY, name TEXT NOT NULL, applied_at_utc TEXT NOT NULL);
PRAGMA journal_mode = WAL;
PRAGMA busy_timeout = 5000;

CREATE TABLE IF NOT EXISTS cameras (
  camera_id TEXT PRIMARY KEY,
  display_name TEXT NOT NULL,
  enabled INTEGER NOT NULL DEFAULT 0 CHECK(enabled IN (0,1)),
  source_type TEXT NOT NULL CHECK(source_type IN ('rtsp','file','synthetic')),
  source_secret_ref TEXT,
  timezone TEXT NOT NULL DEFAULT 'UTC',
  calibration_width INTEGER,
  calibration_height INTEGER,
  created_at_utc TEXT NOT NULL,
  updated_at_utc TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS zones (
  zone_id TEXT PRIMARY KEY,
  camera_id TEXT NOT NULL REFERENCES cameras(camera_id),
  zone_type TEXT NOT NULL CHECK(zone_type IN ('NO_PARKING','BUS_LANE','WHITELIST')),
  geometry_json TEXT NOT NULL,
  coordinate_convention TEXT NOT NULL,
  config_version INTEGER NOT NULL,
  enabled INTEGER NOT NULL DEFAULT 1 CHECK(enabled IN (0,1)),
  valid_from_utc TEXT,
  valid_to_utc TEXT,
  created_at_utc TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_zones_camera_enabled ON zones(camera_id, enabled);
CREATE TABLE IF NOT EXISTS violation_events (
  event_id TEXT PRIMARY KEY,
  camera_id TEXT NOT NULL REFERENCES cameras(camera_id),
  zone_id TEXT REFERENCES zones(zone_id),
  event_type TEXT NOT NULL,
  event_status TEXT NOT NULL CHECK(event_status IN ('PENDING_REVIEW','APPROVED','REJECTED','EVIDENCE_INVALID','ARCHIVED')),
  occurred_at_utc TEXT NOT NULL,
  processed_at_utc TEXT NOT NULL,
  track_id TEXT,
  vehicle_class TEXT,
  dwell_duration_sec REAL,
  technical_confidence REAL CHECK(technical_confidence BETWEEN 0 AND 1),
  original_ocr_text TEXT,
  original_ocr_confidence REAL,
  corrected_plate_text TEXT,
  legal_version_id TEXT REFERENCES legal_versions(legal_version_id),
  legal_assessment_status TEXT NOT NULL DEFAULT 'LEGAL_REFERENCE_UNVERIFIED',
  legal_reference_id TEXT REFERENCES legal_provisions(provision_id),
  software_version TEXT NOT NULL,
  model_version TEXT,
  created_at_utc TEXT NOT NULL,
  updated_at_utc TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_events_status_time ON violation_events(event_status, occurred_at_utc DESC);
CREATE INDEX IF NOT EXISTS idx_events_camera_time ON violation_events(camera_id, occurred_at_utc DESC);
CREATE INDEX IF NOT EXISTS idx_events_zone_time ON violation_events(zone_id, occurred_at_utc DESC);
CREATE TABLE IF NOT EXISTS evidence_files (
  evidence_file_id TEXT PRIMARY KEY,
  event_id TEXT NOT NULL REFERENCES violation_events(event_id),
  artifact_type TEXT NOT NULL,
  relative_path TEXT NOT NULL,
  sha256_hex TEXT NOT NULL CHECK(length(sha256_hex)=64),
  byte_length INTEGER NOT NULL CHECK(byte_length >= 0),
  created_at_utc TEXT NOT NULL,
  UNIQUE(event_id, artifact_type)
);
CREATE INDEX IF NOT EXISTS idx_evidence_event ON evidence_files(event_id);
CREATE TABLE IF NOT EXISTS operator_decisions (
  decision_id TEXT PRIMARY KEY,
  event_id TEXT NOT NULL REFERENCES violation_events(event_id),
  operator_subject TEXT NOT NULL,
  decision TEXT NOT NULL CHECK(decision IN ('APPROVE','REJECT')),
  reason TEXT,
  corrected_plate_text TEXT,
  evidence_integrity_ok INTEGER NOT NULL CHECK(evidence_integrity_ok IN (0,1)),
  decided_at_utc TEXT NOT NULL,
  CHECK(decision <> 'REJECT' OR length(trim(COALESCE(reason,''))) > 0),
  CHECK(decision <> 'APPROVE' OR evidence_integrity_ok = 1)
);
CREATE INDEX IF NOT EXISTS idx_decisions_event_time ON operator_decisions(event_id, decided_at_utc);
CREATE TRIGGER IF NOT EXISTS operator_decisions_no_update BEFORE UPDATE ON operator_decisions
BEGIN SELECT RAISE(ABORT, 'operator decisions are append-only'); END;
CREATE TRIGGER IF NOT EXISTS operator_decisions_no_delete BEFORE DELETE ON operator_decisions
BEGIN SELECT RAISE(ABORT, 'operator decisions are append-only'); END;
CREATE TABLE IF NOT EXISTS audit_log (
  audit_id TEXT PRIMARY KEY,
  occurred_at_utc TEXT NOT NULL,
  actor_subject TEXT NOT NULL,
  action TEXT NOT NULL,
  entity_type TEXT NOT NULL,
  entity_id TEXT NOT NULL,
  request_id TEXT,
  details_json TEXT NOT NULL,
  previous_hash TEXT,
  record_hash TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_audit_entity_time ON audit_log(entity_type, entity_id, occurred_at_utc);
CREATE TRIGGER IF NOT EXISTS audit_log_no_update BEFORE UPDATE ON audit_log
BEGIN SELECT RAISE(ABORT, 'audit records are append-only'); END;
CREATE TRIGGER IF NOT EXISTS audit_log_no_delete BEFORE DELETE ON audit_log
BEGIN SELECT RAISE(ABORT, 'audit records are append-only'); END;
CREATE TABLE IF NOT EXISTS system_config (
  config_key TEXT PRIMARY KEY,
  config_value_json TEXT NOT NULL,
  version INTEGER NOT NULL,
  updated_at_utc TEXT NOT NULL,
  updated_by TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS legal_acts (
  legal_act_id TEXT PRIMARY KEY,
  act_name TEXT NOT NULL,
  act_number TEXT NOT NULL,
  issuing_body TEXT,
  official_source_url TEXT NOT NULL,
  publication_date TEXT,
  lifecycle_status TEXT NOT NULL CHECK(lifecycle_status IN ('IN_FORCE','AMENDED','PARTIALLY_REPEALED','REPEALED','UNKNOWN')),
  created_at_utc TEXT NOT NULL,
  UNIQUE(act_number)
);
CREATE TABLE IF NOT EXISTS legal_versions (
  legal_version_id TEXT PRIMARY KEY,
  legal_act_id TEXT NOT NULL REFERENCES legal_acts(legal_act_id),
  version_label TEXT NOT NULL,
  effective_from TEXT,
  effective_to TEXT,
  amendment_history_json TEXT NOT NULL DEFAULT '[]',
  source_digest TEXT,
  verified_at_utc TEXT,
  verification_status TEXT NOT NULL CHECK(verification_status IN ('VERIFIED','LEGAL_REFERENCE_UNVERIFIED','SUPERSEDED')),
  created_at_utc TEXT NOT NULL,
  UNIQUE(legal_act_id, version_label)
);
CREATE TABLE IF NOT EXISTS legal_provisions (
  provision_id TEXT PRIMARY KEY,
  legal_version_id TEXT NOT NULL REFERENCES legal_versions(legal_version_id),
  article_number TEXT,
  paragraph_number TEXT,
  subparagraph TEXT,
  provision_title TEXT,
  verified_summary TEXT,
  official_source_url TEXT NOT NULL,
  verification_status TEXT NOT NULL CHECK(verification_status IN ('VERIFIED','LEGAL_REFERENCE_UNVERIFIED','SUPERSEDED')),
  verified_at_utc TEXT,
  UNIQUE(legal_version_id, article_number, paragraph_number, subparagraph)
);
CREATE INDEX IF NOT EXISTS idx_legal_provision_status ON legal_provisions(verification_status);
CREATE TABLE IF NOT EXISTS legal_rule_mappings (
  mapping_id TEXT PRIMARY KEY,
  technical_event_type TEXT NOT NULL,
  zone_type TEXT,
  provision_id TEXT NOT NULL REFERENCES legal_provisions(provision_id),
  conditions_json TEXT NOT NULL,
  exceptions_json TEXT NOT NULL DEFAULT '[]',
  mapping_version INTEGER NOT NULL,
  verification_status TEXT NOT NULL CHECK(verification_status IN ('VERIFIED','LEGAL_REFERENCE_UNVERIFIED')),
  valid_from_utc TEXT,
  valid_to_utc TEXT,
  verified_at_utc TEXT
);
CREATE INDEX IF NOT EXISTS idx_legal_mapping_lookup ON legal_rule_mappings(technical_event_type, zone_type, verification_status);
CREATE TABLE IF NOT EXISTS legal_exceptions (
  exception_id TEXT PRIMARY KEY,
  exception_code TEXT NOT NULL,
  description TEXT NOT NULL,
  provision_id TEXT REFERENCES legal_provisions(provision_id),
  applicability_json TEXT NOT NULL,
  verification_status TEXT NOT NULL CHECK(verification_status IN ('VERIFIED','LEGAL_REFERENCE_UNVERIFIED')),
  verified_at_utc TEXT
);
CREATE TABLE IF NOT EXISTS legal_penalties (
  penalty_id TEXT PRIMARY KEY,
  provision_id TEXT NOT NULL REFERENCES legal_provisions(provision_id),
  offence_classification TEXT NOT NULL,
  amount_minor_units INTEGER,
  currency TEXT,
  conditions_json TEXT NOT NULL,
  effective_from TEXT,
  effective_to TEXT,
  verification_status TEXT NOT NULL CHECK(verification_status IN ('VERIFIED','LEGAL_REFERENCE_UNVERIFIED')),
  verified_at_utc TEXT,
  CHECK(verification_status <> 'VERIFIED' OR (amount_minor_units IS NOT NULL AND currency IS NOT NULL))
);
CREATE TABLE IF NOT EXISTS legal_verification_log (
  verification_id TEXT PRIMARY KEY,
  legal_act_id TEXT REFERENCES legal_acts(legal_act_id),
  provision_id TEXT REFERENCES legal_provisions(provision_id),
  verified_at_utc TEXT NOT NULL,
  verifier_subject TEXT NOT NULL,
  source_url TEXT NOT NULL,
  source_digest TEXT,
  outcome TEXT NOT NULL CHECK(outcome IN ('VERIFIED','LEGAL_REFERENCE_UNVERIFIED','SUPERSEDED')),
  notes TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_legal_verify_act_time ON legal_verification_log(legal_act_id, verified_at_utc DESC);

CREATE TRIGGER IF NOT EXISTS event_status_transition_guard
BEFORE UPDATE OF event_status ON violation_events
WHEN NOT (
  OLD.event_status = NEW.event_status OR
  (OLD.event_status = 'PENDING_REVIEW' AND NEW.event_status IN ('APPROVED','REJECTED','EVIDENCE_INVALID')) OR
  (OLD.event_status IN ('APPROVED','REJECTED','EVIDENCE_INVALID') AND NEW.event_status = 'ARCHIVED')
)
BEGIN SELECT RAISE(ABORT, 'invalid event status transition'); END;
