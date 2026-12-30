#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace prishtina {

struct EvidenceArtifact { std::string name; std::vector<std::uint8_t> bytes; };
struct EvidenceFileRecord { std::string name; std::string sha256; std::uint64_t byte_length{}; };

class EvidencePackage {
 public:
  // Metadata is a caller-serialized JSON document. Raw scene bytes are copied unchanged.
  bool create(const std::string& directory, const std::string& event_id,
              const std::vector<EvidenceArtifact>& artifacts,
              const std::string& evidence_json, std::string& error,
              std::vector<EvidenceFileRecord>* records = nullptr) const;
  bool verify(const std::string& directory, const std::string& event_id,
              std::string& error) const;
  static std::string sha256(const std::vector<std::uint8_t>& bytes);
};

}  // namespace prishtina
