#pragma once

#include "prishtina/core/types.hpp"
#include "prishtina/evidence/evidence_package.hpp"

#include <sqlite3.h>
#include <string>
#include <mutex>
#include <vector>

namespace prishtina {

struct StoredEvent {
  ViolationCandidate candidate;
  std::string vehicle_class;
  std::string original_ocr_text{"UNREADABLE"};
  double ocr_confidence{};
  std::string legal_version_id;
  std::string software_version{"0.1.0"};
  std::string model_version;
};

class EventStore {
 public:
  EventStore() = default;
  ~EventStore();
  EventStore(const EventStore&) = delete;
  EventStore& operator=(const EventStore&) = delete;
  bool open(const std::string& path, std::string& error);
  bool initialize(const std::string& schema_path, std::string& error);
  bool insert_event(const StoredEvent& event, const std::vector<EvidenceFileRecord>& files,
                    std::string& error);
  void close();
 private:
  sqlite3* db_{};
  std::mutex mutex_;
};
}  // namespace prishtina
