#include "prishtina/database/event_store.hpp"

#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <ctime>

namespace prishtina {
namespace {
bool exec(sqlite3* db, const char* sql, std::string& error) {
  char* message = nullptr;
  if (sqlite3_exec(db, sql, nullptr, nullptr, &message) == SQLITE_OK) return true;
  error = message ? message : sqlite3_errmsg(db);
  sqlite3_free(message);
  return false;
}
bool bind_text(sqlite3_stmt* stmt, int index, const std::string& value) {
  return sqlite3_bind_text(stmt, index, value.c_str(), -1, SQLITE_TRANSIENT) == SQLITE_OK;
}
std::string timestamp(UtcTime time) {
  const auto seconds = std::chrono::time_point_cast<std::chrono::seconds>(time);
  const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(time - seconds).count();
  const std::time_t value = std::chrono::system_clock::to_time_t(seconds);
  std::tm utc{};
  gmtime_r(&value, &utc);
  std::ostringstream out;
  out << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.' << std::setw(3) << std::setfill('0') << millis << 'Z';
  return out.str();
}
}
EventStore::~EventStore() { close(); }
bool EventStore::open(const std::string& path, std::string& error) {
  close();
  if (sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK) {
    error = db_ ? sqlite3_errmsg(db_) : "sqlite open failed";
    close(); return false;
  }
  if (!exec(db_, "PRAGMA foreign_keys=ON; PRAGMA journal_mode=WAL; PRAGMA busy_timeout=5000;", error)) { close(); return false; }
  error.clear(); return true;
}
bool EventStore::initialize(const std::string& schema_path, std::string& error) {
  if (!db_) { error = "database is not open"; return false; }
  std::ifstream in(schema_path);
  if (!in) { error = "cannot open SQL schema: " + schema_path; return false; }
  const std::string sql((std::istreambuf_iterator<char>(in)), {});
  return exec(db_, sql.c_str(), error);
}
bool EventStore::insert_event(const StoredEvent& e, const std::vector<EvidenceFileRecord>& files,
                              std::string& error) {
  if (!db_) { error = "database is not open"; return false; }
  if (!exec(db_, "BEGIN IMMEDIATE", error)) return false;
  const char* sql = "INSERT INTO violation_events(event_id,camera_id,zone_id,event_type,event_status,occurred_at_utc,processed_at_utc,track_id,vehicle_class,dwell_duration_sec,technical_confidence,original_ocr_text,original_ocr_confidence,legal_version_id,legal_assessment_status,legal_reference_id,software_version,model_version,created_at_utc,updated_at_utc) VALUES(?,?,?,?, 'PENDING_REVIEW',?,?,?,?,?,?,?,?,?, ?,NULL,?,?,?,?)";
  sqlite3_stmt* stmt = nullptr;
  bool ok = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK;
  if (!ok) error = sqlite3_errmsg(db_);
  const auto& c = e.candidate;
  if (ok) {
    const std::string type = c.type == ViolationType::PotentialNoParking ? "POTENTIAL_NO_PARKING" : "POTENTIAL_BUS_LANE";
    const std::string track = std::to_string(c.track_id);
    const auto time = timestamp(c.occurred_at_utc);
    int i = 1;
    ok = bind_text(stmt,i++,c.event_id) && bind_text(stmt,i++,c.camera_id) && bind_text(stmt,i++,c.zone_id) &&
         bind_text(stmt,i++,type) && bind_text(stmt,i++,time) && bind_text(stmt,i++,time) && bind_text(stmt,i++,track) &&
         bind_text(stmt,i++,e.vehicle_class) && sqlite3_bind_double(stmt,i++,c.dwell_duration_seconds)==SQLITE_OK &&
         sqlite3_bind_double(stmt,i++,c.technical_confidence)==SQLITE_OK && bind_text(stmt,i++,e.original_ocr_text) &&
         sqlite3_bind_double(stmt,i++,e.ocr_confidence)==SQLITE_OK;
    if (ok) {
      if (e.legal_version_id.empty()) ok = sqlite3_bind_null(stmt,i++) == SQLITE_OK;
      else ok = bind_text(stmt,i++,e.legal_version_id);
    }
    ok = ok && bind_text(stmt,i++,c.legal_assessment_status) && bind_text(stmt,i++,e.software_version) &&
         bind_text(stmt,i++,e.model_version) && bind_text(stmt,i++,time) && bind_text(stmt,i++,time);
    if (ok && sqlite3_step(stmt) != SQLITE_DONE) { ok = false; error = sqlite3_errmsg(db_); }
    if (!ok && error.empty()) error = sqlite3_errmsg(db_);
  }
  if (stmt) sqlite3_finalize(stmt);
  const char* file_sql = "INSERT INTO evidence_files(evidence_file_id,event_id,artifact_type,relative_path,sha256_hex,byte_length,created_at_utc) VALUES(lower(hex(randomblob(16))),?,?,?,?,?,?)";
  for (const auto& file : files) {
    if (!ok) break;
    sqlite3_stmt* fs = nullptr;
    ok = sqlite3_prepare_v2(db_, file_sql, -1, &fs, nullptr) == SQLITE_OK;
    if (ok) ok = bind_text(fs,1,c.event_id) && bind_text(fs,2,file.name) && bind_text(fs,3,file.name) &&
                 bind_text(fs,4,file.sha256) && sqlite3_bind_int64(fs,5,static_cast<sqlite3_int64>(file.byte_length))==SQLITE_OK &&
                 bind_text(fs,6,timestamp(c.occurred_at_utc)) && sqlite3_step(fs)==SQLITE_DONE;
    if (!ok) error = sqlite3_errmsg(db_);
    if (fs) sqlite3_finalize(fs);
  }
  if (ok) ok = exec(db_, "COMMIT", error);
  else { std::string ignored; exec(db_, "ROLLBACK", ignored); }
  return ok;
}
void EventStore::close() { if (db_) { sqlite3_close_v2(db_); db_ = nullptr; } }
}  // namespace prishtina
