#include "prishtina/database/event_store.hpp"

#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <ctime>
#include <array>
#include <openssl/rand.h>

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
std::string uuid_v4() {
  std::array<unsigned char,16> b{};
  if(RAND_bytes(b.data(),static_cast<int>(b.size()))!=1) return {};
  b[6]=(b[6]&0x0f)|0x40;b[8]=(b[8]&0x3f)|0x80;
  std::ostringstream out;out<<std::hex<<std::setfill('0');
  for(std::size_t i=0;i<b.size();++i){if(i==4||i==6||i==8||i==10)out<<'-';out<<std::setw(2)<<static_cast<unsigned>(b[i]);}
  return out.str();
}
std::string sha256_text(const std::string& value) {
  std::vector<std::uint8_t> bytes(value.begin(),value.end());
  return EvidencePackage::sha256(bytes);
}
std::string json_escape(const std::string& value){
  std::ostringstream out;
  for(unsigned char c:value){if(c=='"'||c=='\\')out<<'\\'<<static_cast<char>(c);else if(c<0x20)out<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<static_cast<unsigned>(c);else out<<static_cast<char>(c);}
  return out.str();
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
  if(!exec(db_, sql.c_str(), error))return false;
  sqlite3_stmt* migration=nullptr;
  if(sqlite3_prepare_v2(db_,"INSERT OR IGNORE INTO schema_migrations(version,name,applied_at_utc) VALUES(1,'initial_schema',?)",-1,&migration,nullptr)!=SQLITE_OK){error=sqlite3_errmsg(db_);return false;}
  const bool ok=bind_text(migration,1,timestamp(std::chrono::system_clock::now()))&&sqlite3_step(migration)==SQLITE_DONE;
  if(!ok)error=sqlite3_errmsg(db_);
  sqlite3_finalize(migration);return ok;
}
bool EventStore::insert_event(const StoredEvent& e, const std::vector<EvidenceFileRecord>& files,
                              std::string& error) {
  std::lock_guard lock(mutex_);
  if (!db_) { error = "database is not open"; return false; }
  if(e.candidate.event_id.empty()||e.candidate.camera_id.empty()||e.candidate.zone_id.empty()||files.empty()){
    error="event identity and evidence records are required";return false;
  }
  if (!exec(db_, "BEGIN IMMEDIATE", error)) return false;
  const char* sql = "INSERT INTO violation_events(event_id,camera_id,zone_id,event_type,event_status,occurred_at_utc,processed_at_utc,track_id,vehicle_class,dwell_duration_sec,technical_confidence,original_ocr_text,original_ocr_confidence,legal_version_id,legal_assessment_status,legal_reference_id,software_version,model_version,created_at_utc,updated_at_utc) VALUES(?,?,?,?, 'PENDING_REVIEW',?,?,?,?,?,?,?,?,?,?,?, ?,?, ?,?)";
  sqlite3_stmt* stmt = nullptr;
  bool ok = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK;
  if (!ok) error = sqlite3_errmsg(db_);
  const auto& c = e.candidate;
  if (ok) {
    const std::string type = c.type == ViolationType::PotentialNoParking ? "POTENTIAL_NO_PARKING" : "POTENTIAL_BUS_LANE";
    const std::string track = std::to_string(c.track_id);
    const auto time = timestamp(c.occurred_at_utc);
    const auto processed = timestamp(std::chrono::system_clock::now());
    int i = 1;
    ok = bind_text(stmt,i++,c.event_id) && bind_text(stmt,i++,c.camera_id) && bind_text(stmt,i++,c.zone_id) &&
         bind_text(stmt,i++,type) && bind_text(stmt,i++,time) && bind_text(stmt,i++,processed) && bind_text(stmt,i++,track) &&
         bind_text(stmt,i++,e.vehicle_class) && sqlite3_bind_double(stmt,i++,c.dwell_duration_seconds)==SQLITE_OK &&
         sqlite3_bind_double(stmt,i++,c.technical_confidence)==SQLITE_OK && bind_text(stmt,i++,e.original_ocr_text) &&
         sqlite3_bind_double(stmt,i++,e.ocr_confidence)==SQLITE_OK;
    if (ok) {
      if (e.legal_version_id.empty()) ok = sqlite3_bind_null(stmt,i++) == SQLITE_OK;
      else ok = bind_text(stmt,i++,e.legal_version_id);
    }
    ok = ok && bind_text(stmt,i++,c.legal_assessment_status);
    if(ok){if(c.legal_reference_id.empty())ok=sqlite3_bind_null(stmt,i++)==SQLITE_OK;else ok=bind_text(stmt,i++,c.legal_reference_id);}
    ok = ok && bind_text(stmt,i++,e.software_version) &&
         bind_text(stmt,i++,e.model_version) && bind_text(stmt,i++,processed) && bind_text(stmt,i++,processed);
    if (ok && sqlite3_step(stmt) != SQLITE_DONE) { ok = false; error = sqlite3_errmsg(db_); }
    if (!ok && error.empty()) error = sqlite3_errmsg(db_);
  }
  if (stmt) sqlite3_finalize(stmt);
  const char* file_sql = "INSERT INTO evidence_files(evidence_file_id,event_id,artifact_type,relative_path,sha256_hex,byte_length,created_at_utc) VALUES(?,?,?,?,?,?,?)";
  for (const auto& file : files) {
    if (!ok) break;
    sqlite3_stmt* fs = nullptr;
    ok = sqlite3_prepare_v2(db_, file_sql, -1, &fs, nullptr) == SQLITE_OK;
    const auto file_id=uuid_v4();
    if (ok) ok = !file_id.empty() && bind_text(fs,1,file_id) && bind_text(fs,2,c.event_id) && bind_text(fs,3,file.name) && bind_text(fs,4,file.name) &&
                 bind_text(fs,5,file.sha256) && sqlite3_bind_int64(fs,6,static_cast<sqlite3_int64>(file.byte_length))==SQLITE_OK &&
                 bind_text(fs,7,timestamp(c.occurred_at_utc)) && sqlite3_step(fs)==SQLITE_DONE;
    if (!ok) error = sqlite3_errmsg(db_);
    if (fs) sqlite3_finalize(fs);
  }
  if(ok){
    const std::string audit_id=uuid_v4(), occurred=timestamp(std::chrono::system_clock::now()), actor="system:ingest";
    sqlite3_stmt* previous_stmt=nullptr;std::string previous;
    if(audit_id.empty()||sqlite3_prepare_v2(db_,"SELECT record_hash FROM audit_log ORDER BY rowid DESC LIMIT 1",-1,&previous_stmt,nullptr)!=SQLITE_OK)ok=false;
    if(ok&&sqlite3_step(previous_stmt)==SQLITE_ROW){const auto* value=sqlite3_column_text(previous_stmt,0);if(value)previous=reinterpret_cast<const char*>(value);}
    if(previous_stmt)sqlite3_finalize(previous_stmt);
    const std::string action="EVENT_CREATED", entity="violation_event", details="{\"event_status\":\"PENDING_REVIEW\",\"legal_assessment_status\":\""+json_escape(c.legal_assessment_status)+"\"}";
    const std::string record_hash=sha256_text(previous+"\n"+occurred+"\n"+actor+"\n"+action+"\n"+entity+"\n"+c.event_id+"\n"+details);
    sqlite3_stmt* audit=nullptr;
    if(ok)ok=!record_hash.empty()&&sqlite3_prepare_v2(db_,"INSERT INTO audit_log(audit_id,occurred_at_utc,actor_subject,action,entity_type,entity_id,details_json,previous_hash,record_hash) VALUES(?,?,?,?,?,?,?,?,?)",-1,&audit,nullptr)==SQLITE_OK;
    if(ok)ok=bind_text(audit,1,audit_id)&&bind_text(audit,2,occurred)&&bind_text(audit,3,actor)&&bind_text(audit,4,action)&&bind_text(audit,5,entity)&&bind_text(audit,6,c.event_id)&&bind_text(audit,7,details)&&bind_text(audit,8,previous)&&bind_text(audit,9,record_hash)&&sqlite3_step(audit)==SQLITE_DONE;
    if(!ok)error=sqlite3_errmsg(db_);
    if(audit)sqlite3_finalize(audit);
  }
  if (ok) { ok=exec(db_, "COMMIT", error); if(!ok){std::string ignored;exec(db_,"ROLLBACK",ignored);} }
  else { std::string ignored; exec(db_, "ROLLBACK", ignored); }
  return ok;
}
void EventStore::close() { if (db_) { sqlite3_close_v2(db_); db_ = nullptr; } }
}  // namespace prishtina
