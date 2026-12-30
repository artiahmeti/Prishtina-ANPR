#include "prishtina/evidence/evidence_package.hpp"

#include <openssl/evp.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>

namespace prishtina {
namespace fs = std::filesystem;
namespace {
bool safe_name(const std::string& name) {
  if (name.empty() || name == "." || name == "..") return false;
  for (const unsigned char c : name) {
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return false;
  }
  return true;
}
bool atomic_write(const fs::path& destination, const std::vector<std::uint8_t>& data,
                  std::string& error) {
  const auto temporary = destination.string() + ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out) { error = "cannot create evidence temporary file"; return false; }
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    out.flush();
    if (!out) { error = "failed while writing evidence file"; fs::remove(temporary); return false; }
  }
  std::error_code ec;
  fs::rename(temporary, destination, ec);
  if (ec) { fs::remove(temporary); error = "cannot atomically publish evidence file: " + ec.message(); return false; }
  return true;
}
std::vector<std::uint8_t> read_file(const fs::path& path) {
  std::error_code ec;
  if (!fs::is_regular_file(path, ec) || ec || fs::is_symlink(path, ec) || ec) return {};
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
std::string json_escape(const std::string& input) {
  std::ostringstream out;
  for (unsigned char c : input) {
    if (c == '"' || c == '\\') out << '\\' << static_cast<char>(c);
    else if (c < 0x20) out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
    else out << static_cast<char>(c);
  }
  return out.str();
}
}

std::string EvidencePackage::sha256(const std::vector<std::uint8_t>& bytes) {
  std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
  unsigned int length = 0;
  EVP_MD_CTX* ctx = EVP_MD_CTX_new();
  if (!ctx) return {};
  const bool ok = EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1 &&
                  EVP_DigestUpdate(ctx, bytes.data(), bytes.size()) == 1 &&
                  EVP_DigestFinal_ex(ctx, digest.data(), &length) == 1;
  EVP_MD_CTX_free(ctx);
  if (!ok) return {};
  std::ostringstream out;
  out << std::hex << std::setfill('0');
  for (unsigned int i = 0; i < length; ++i) out << std::setw(2) << static_cast<unsigned>(digest[i]);
  return out.str();
}

bool EvidencePackage::create(const std::string& directory, const std::string& event_id,
                             const std::vector<EvidenceArtifact>& artifacts,
                             const std::string& evidence_json, std::string& error,
                             std::vector<EvidenceFileRecord>* output_records) const {
  if (!safe_name(event_id) || artifacts.empty()) { error = "invalid event id or empty evidence package"; return false; }
  const std::set<std::string> required{"raw_scene.jpg", "scene_wide.jpg", "vehicle_crop.jpg", "plate_crop.jpg"};
  std::set<std::string> supplied;
  for (const auto& artifact : artifacts) supplied.insert(artifact.name);
  for (const auto& name : required) if (!supplied.contains(name)) {
    error = "required evidence artifact missing: " + name; return false;
  }
  const fs::path root = fs::path(directory) / event_id;
  std::error_code ec;
  if (fs::exists(root, ec)) { error = "evidence event directory already exists"; return false; }
  if (!fs::create_directories(root, ec) || ec) { error = "cannot create evidence directory: " + ec.message(); return false; }
  std::vector<EvidenceFileRecord> records;
  for (const auto& artifact : artifacts) {
    if (!safe_name(artifact.name) || artifact.name == "manifest.json" || artifact.name == "evidence.json") {
      error = "invalid or reserved evidence artifact name"; fs::remove_all(root); return false;
    }
    const auto hash = sha256(artifact.bytes);
    if (hash.empty() || !atomic_write(root / artifact.name, artifact.bytes, error)) { fs::remove_all(root); return false; }
    records.push_back({artifact.name, hash, artifact.bytes.size()});
  }
  const std::vector<std::uint8_t> metadata(evidence_json.begin(), evidence_json.end());
  if (!atomic_write(root / "evidence.json", metadata, error)) { fs::remove_all(root); return false; }
  records.push_back({"evidence.json", sha256(metadata), metadata.size()});
  std::ostringstream manifest;
  manifest << "{\"event_id\":\"" << json_escape(event_id) << "\",\"algorithm\":\"SHA-256\",\"files\":[";
  for (std::size_t i = 0; i < records.size(); ++i) {
    if (i) manifest << ',';
    manifest << "{\"name\":\"" << json_escape(records[i].name) << "\",\"sha256\":\""
             << records[i].sha256 << "\",\"byte_length\":" << records[i].byte_length << '}';
  }
  manifest << "]}";
  const auto text = manifest.str();
  if (!atomic_write(root / "manifest.json", {text.begin(), text.end()}, error)) { fs::remove_all(root); return false; }
  if (output_records) *output_records = records;
  if (output_records) output_records->push_back({"manifest.json", sha256({text.begin(), text.end()}), text.size()});
  error.clear();
  return true;
}

bool EvidencePackage::verify(const std::string& directory, const std::string& event_id,
                             std::string& error) const {
  if (!safe_name(event_id)) { error = "invalid event id"; return false; }
  const fs::path root = fs::path(directory) / event_id;
  std::error_code ec;
  if (!fs::is_directory(root, ec) || ec || fs::is_symlink(root, ec) || ec) {
    error = "evidence event directory is missing or unsafe"; return false;
  }
  if (fs::is_symlink(root / "manifest.json", ec) || ec) { error = "evidence manifest is unsafe"; return false; }
  std::ifstream manifest(root / "manifest.json");
  if (!manifest) { error = "evidence manifest missing"; return false; }
  const std::string contents((std::istreambuf_iterator<char>(manifest)), {});
  // Manifest entries are emitted in a strict format by create(); parse only this bounded format.
  const std::string event_marker = "\"event_id\":\"" + json_escape(event_id) + "\"";
  if (contents.find(event_marker) == std::string::npos ||
      contents.find("\"algorithm\":\"SHA-256\"") == std::string::npos) {
    error = "manifest event identity or digest algorithm is invalid"; return false;
  }
  std::size_t position = contents.find("\"files\":[");
  if (position == std::string::npos) { error = "invalid evidence manifest"; return false; }
  position += 9;
  std::size_t count = 0;
  while ((position = contents.find("{\"name\":\"", position)) != std::string::npos) {
    const auto name_start = position + 9;
    const auto name_end = contents.find('"', name_start);
    const auto hash_key = contents.find("\"sha256\":\"", name_end);
    if (name_end == std::string::npos || hash_key == std::string::npos) { error = "invalid manifest entry"; return false; }
    const auto hash_start = hash_key + 10;
    const auto hash_end = contents.find('"', hash_start);
    const auto length_key = contents.find("\"byte_length\":", hash_end);
    const auto entry_end = contents.find('}', length_key);
    const std::string name = contents.substr(name_start, name_end - name_start);
    const std::string expected = contents.substr(hash_start, hash_end - hash_start);
    if (!safe_name(name) || hash_end == std::string::npos || length_key == std::string::npos ||
        entry_end == std::string::npos || expected.size() != 64) { error = "unsafe or malformed manifest entry"; return false; }
    std::uint64_t expected_length{};
    constexpr std::size_t length_value_offset = sizeof("\"byte_length\":") - 1;
    try { expected_length = std::stoull(contents.substr(length_key + length_value_offset,
                                                       entry_end - (length_key + length_value_offset))); }
    catch (...) { error = "invalid evidence byte length"; return false; }
    const auto bytes = read_file(root / name);
    const auto actual = sha256(bytes);
    if (actual.empty() || actual != expected || bytes.size() != expected_length) { error = "evidence integrity mismatch: " + name; return false; }
    ++count;
    position = hash_end + 1;
  }
  if (count == 0) { error = "manifest contains no files"; return false; }
  error.clear(); return true;
}
}  // namespace prishtina
