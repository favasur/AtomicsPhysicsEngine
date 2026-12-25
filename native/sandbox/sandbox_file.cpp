#include "sandbox_file.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <vector>

namespace sandbox {
namespace {

constexpr uint32_t kMagic = 0x58425341u;  // "ASBX"
constexpr uint32_t kSectionTunn = 0x4E4E5554u;  // "TUNN"
constexpr uint32_t kSectionSupp = 0x50505553u;  // "SUPP"
constexpr uint32_t kMaxSections = 4096;

void putU8(std::string& b, uint8_t v) { b.push_back(static_cast<char>(v)); }
void putU16(std::string& b, uint16_t v) {
  const char bytes[2] = { static_cast<char>(v & 0xff), static_cast<char>((v >> 8) & 0xff) };
  b.append(bytes, 2);
}
void putU32(std::string& b, uint32_t v) {
  char bytes[4];
  for (int i = 0; i < 4; i++) bytes[i] = static_cast<char>((v >> (8 * i)) & 0xff);
  b.append(bytes, 4);
}
void putDouble(std::string& b, double v) {
  uint64_t bits = 0;
  std::memcpy(&bits, &v, sizeof bits);
  char bytes[8];
  for (int i = 0; i < 8; i++) bytes[i] = static_cast<char>((bits >> (8 * i)) & 0xff);
  b.append(bytes, 8);
}

class Reader {
 public:
  Reader(const char* data, std::size_t size) : data_(data), size_(size) {}
  bool u8(uint8_t& out) {
    if (pos_ + 1 > size_) return false;
    out = static_cast<uint8_t>(data_[pos_++]);
    return true;
  }
  bool u16(uint16_t& out) {
    if (pos_ + 2 > size_) return false;
    uint16_t v = 0;
    for (int i = 0; i < 2; i++) v |= static_cast<uint16_t>(static_cast<uint8_t>(data_[pos_ + i])) << (8 * i);
    pos_ += 2;
    out = v;
    return true;
  }
  bool u32(uint32_t& out) {
    if (pos_ + 4 > size_) return false;
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= static_cast<uint32_t>(static_cast<uint8_t>(data_[pos_ + i])) << (8 * i);
    pos_ += 4;
    out = v;
    return true;
  }
  bool f64(double& out) {
    if (pos_ + 8 > size_) return false;
    uint64_t bits = 0;
    for (int i = 0; i < 8; i++) bits |= static_cast<uint64_t>(static_cast<uint8_t>(data_[pos_ + i])) << (8 * i);
    pos_ += 8;
    std::memcpy(&out, &bits, sizeof out);
    return true;
  }
  // Returns a pointer to the next n bytes and moves past them, or nullptr if fewer than n bytes remain.
  const char* take(std::size_t n) {
    if (n > size_ - pos_) return nullptr;
    const char* p = data_ + pos_;
    pos_ += n;
    return p;
  }
  std::size_t left() const { return size_ - pos_; }

 private:
  const char* data_;
  std::size_t size_;
  std::size_t pos_ = 0;
};

bool fail(std::string* error, const std::string& msg) {
  if (error) *error = msg;
  return false;
}

}  // namespace

bool saveSandboxFile(const std::string& path, const WorldAdapter& world, const EditStore& store,
                     std::string* error) {
  if (error) error->clear();
  const std::vector<ExcavationRecord> nodes = store.tunnelNodes(world);
  const std::vector<SupportBeam> beams = store.supportBeams(world);
  if (nodes.size() > (std::numeric_limits<uint32_t>::max)() ||
      beams.size() > (std::numeric_limits<uint32_t>::max)()) {
    return fail(error, "too many records");
  }

  std::string tunn;
  putU32(tunn, static_cast<uint32_t>(nodes.size()));
  for (const ExcavationRecord& n : nodes) {
    putU8(tunn, n.body);
    putU8(tunn, n.ore);
    putU16(tunn, 0);
    putDouble(tunn, n.nx);
    putDouble(tunn, n.ny);
    putDouble(tunn, n.nz);
    putDouble(tunn, n.height);
    putDouble(tunn, n.radius);
    putDouble(tunn, n.collapse);
  }

  std::string supp;
  putU32(supp, static_cast<uint32_t>(beams.size()));
  for (const SupportBeam& s : beams) {
    putU8(supp, s.body);
    putU8(supp, 0);
    putU16(supp, 0);
    putDouble(supp, s.a.nx);
    putDouble(supp, s.a.ny);
    putDouble(supp, s.a.nz);
    putDouble(supp, s.a.height);
    putDouble(supp, s.b.nx);
    putDouble(supp, s.b.ny);
    putDouble(supp, s.b.nz);
    putDouble(supp, s.b.height);
    putDouble(supp, s.radius);
  }

  std::string file;
  putU32(file, kMagic);
  putU32(file, SandboxFileVersion);
  putU32(file, 2);  // section count
  putU32(file, kSectionTunn);
  putU32(file, static_cast<uint32_t>(tunn.size()));
  file.append(tunn);
  putU32(file, kSectionSupp);
  putU32(file, static_cast<uint32_t>(supp.size()));
  file.append(supp);

  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return fail(error, "cannot open '" + path + "' for writing");
  out.write(file.data(), static_cast<std::streamsize>(file.size()));
  out.flush();
  if (!out) return fail(error, "cannot write '" + path + "'");
  return true;
}

bool loadSandboxFile(const std::string& path, const WorldAdapter& world, EditStore& store, SandboxSaveStats* stats,
                     std::string* error) {
  if (error) error->clear();
  if (stats) *stats = SandboxSaveStats{};
  std::ifstream in(path, std::ios::binary);
  if (!in) return fail(error, "cannot open '" + path + "'");
  std::string file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (!in.good() && !in.eof()) return fail(error, "cannot read '" + path + "'");
  Reader r(file.data(), file.size());
  uint32_t magic = 0, version = 0, sections = 0;
  if (!r.u32(magic) || !r.u32(version) || !r.u32(sections)) return fail(error, "short header");
  if (magic != kMagic) return fail(error, "not a sandbox file");
  if (version == 0 || version > SandboxFileVersion) return fail(error, "unsupported sandbox file version");
  if (sections > kMaxSections) return fail(error, "too many sections");

  std::vector<ExcavationRecord> nodes;
  std::vector<SupportBeam> beams;
  for (uint32_t i = 0; i < sections; i++) {
    uint32_t tag = 0, bytes = 0;
    if (!r.u32(tag) || !r.u32(bytes)) return fail(error, "short section header");
    const char* payload = r.take(bytes);
    if (payload == nullptr) return fail(error, "section runs past the end of the file");
    if (tag == kSectionTunn) {
      Reader s(payload, bytes);
      uint32_t count = 0;
      if (!s.u32(count)) return fail(error, "short TUNN section");
      if (count > s.left() / 52u) return fail(error, "bad TUNN record count");
      for (uint32_t k = 0; k < count; k++) {
        ExcavationRecord n;
        uint8_t body = 0, ore = 0;
        uint16_t reserved = 0;
        if (!s.u8(body) || !s.u8(ore) || !s.u16(reserved)) return fail(error, "short TUNN record");
        n.body = body;
        n.ore = ore;
        n.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
        if (!s.f64(n.nx) || !s.f64(n.ny) || !s.f64(n.nz) || !s.f64(n.height) || !s.f64(n.radius) ||
            !s.f64(n.collapse)) {
          return fail(error, "short TUNN record");
        }
        if (!std::isfinite(n.nx) || !std::isfinite(n.ny) || !std::isfinite(n.nz) || !std::isfinite(n.height) ||
            !std::isfinite(n.radius) || !std::isfinite(n.collapse) || !(n.radius > 0.0) || n.collapse < 0.0 ||
            !((n.nx * n.nx + n.ny * n.ny + n.nz * n.nz) > 1e-12)) {
          return fail(error, "bad TUNN record");
        }
        nodes.push_back(n);
      }
      if (s.left() != 0) return fail(error, "bad TUNN section size");
    } else if (tag == kSectionSupp) {
      Reader s(payload, bytes);
      uint32_t count = 0;
      if (!s.u32(count)) return fail(error, "short SUPP section");
      if (count > s.left() / 76u) return fail(error, "bad SUPP record count");
      for (uint32_t k = 0; k < count; k++) {
        SupportBeam b;
        uint8_t body = 0, pad0 = 0;
        uint16_t pad1 = 0;
        if (!s.u8(body) || !s.u8(pad0) || !s.u16(pad1)) return fail(error, "short SUPP record");
        b.body = body;
        if (!s.f64(b.a.nx) || !s.f64(b.a.ny) || !s.f64(b.a.nz) || !s.f64(b.a.height) || !s.f64(b.b.nx) ||
            !s.f64(b.b.ny) || !s.f64(b.b.nz) || !s.f64(b.b.height) || !s.f64(b.radius)) {
          return fail(error, "short SUPP record");
        }
        if (!std::isfinite(b.a.nx) || !std::isfinite(b.a.ny) || !std::isfinite(b.a.nz) || !std::isfinite(b.a.height) ||
            !std::isfinite(b.b.nx) || !std::isfinite(b.b.ny) || !std::isfinite(b.b.nz) || !std::isfinite(b.b.height) ||
            !std::isfinite(b.radius) || !(b.radius > 0.0)) {
          return fail(error, "bad SUPP record");
        }
        beams.push_back(b);
      }
      if (s.left() != 0) return fail(error, "bad SUPP section size");
    }
  }

  const uint8_t body = static_cast<uint8_t>(world.body());
  for (ExcavationRecord& n : nodes) {
    if (n.body != body) continue;
    ExcavationRecord added = n;
    if (store.addTunnelNode(world, added) && stats) stats->tunnels++;
  }
  for (SupportBeam& b : beams) {
    if (b.body != body) continue;
    SupportBeam added = b;
    if (store.addSupportBeam(world, added) && stats) stats->supports++;
  }
  return true;
}

}  // namespace sandbox
