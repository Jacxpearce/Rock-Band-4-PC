// Characters (character_mods.h): Guitar Hero World Tour character mods made into Rock Band 4 costumes.
//
// The formats read, all from the player's own files:
// - Guitar Hero World Tour PC (big-endian): the .skin.xen scene (materials, sectors, geoms, sMeshes: the weighted
//   vertices, their UV block, triangle strips), the .tex.xen texture dictionary (DDS images by name checksum) and the
//   .ske.xen skeleton (bone name checksums, parents, bind matrices).
// - Rock Band 4 PS4 (little-endian): main_ps4.hdr (the archive index, encrypted), its .ark files, .char_ps4 outfits
//   (read only for the names of their meshes, textures and skeleton, in order), .skel_ps4 skeletons, HXMESH meshes and
//   .bmp_ps4 / .png_ps4 textures (block-compressed, linear).
//
// Fitting: a Guitar Hero rocker and a Rock Band 4 musician have the same kind of skeleton (pelvis, spine, arms, legs,
// fingers), each bone named. Each vertex follows its Guitar Hero bones onto the Rock Band 4 bones they stand for: a
// leg, arm or finger bone turned (and the long ones scaled along their length) from its Guitar Hero direction to its
// Rock Band 4 one; the others moved by the gap between the two joints. A bone with no Rock Band 4 counterpart (the
// face's, the accessory chains for hair and cloth, the instruments') goes with its nearest ancestor that has one.

#include "character_mods.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <unordered_map>

#include "stb_image.h"  // PNG textures (its implementation is zip.cpp's)

#ifndef CHARACTER_MODS_TOOL
#include "dlc.h"      // GameUserDataFolder
#include "install.h"  // GameDataRoot
#include "launcher_log.h"
#else
#include <cstdio>
#define Log(...) (std::printf(__VA_ARGS__), std::printf("\n"))
#endif

namespace launcher::characters {
namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------------------------------------------------------
// Bytes

using Bytes = std::vector<uint8_t>;

struct Failure : std::runtime_error {
  using std::runtime_error::runtime_error;
};
[[noreturn]] void Fail(const std::string& why) { throw Failure(why); }

std::string Utf8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
fs::path FromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

bool ReadFile(const fs::path& path, Bytes& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  const std::streamoff size = f.tellg();
  if (size < 0) return false;
  f.seekg(0);
  out.resize(size_t(size));
  return size == 0 || bool(f.read(reinterpret_cast<char*>(out.data()), size));
}
Bytes ReadAll(const fs::path& path) {
  Bytes b;
  if (!ReadFile(path, b)) Fail("cannot read " + Utf8(path));
  return b;
}
bool WriteFileAtomically(const fs::path& path, const Bytes& data) {
  fs::path part = path;
  part += ".part";
  {
    std::ofstream f(part, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (!data.empty()) f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    if (!f) return false;
  }
  std::error_code ec;
  fs::rename(part, path, ec);
  if (ec) fs::remove(part, ec);
  return !ec;
}

// A bounds-checked reader of either byte order.
struct Reader {
  const uint8_t* p = nullptr;
  size_t n = 0;
  size_t o = 0;
  bool be = false;
  Reader(const Bytes& b, bool big_endian) : p(b.data()), n(b.size()), be(big_endian) {}
  void Need(size_t at, size_t k) const {
    if (at > n || k > n - at) Fail("a file ends early");
  }
  uint32_t U32At(size_t at) const {
    Need(at, 4);
    const uint8_t* q = p + at;
    return be ? (uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3])
              : (uint32_t(q[3]) << 24 | uint32_t(q[2]) << 16 | uint32_t(q[1]) << 8 | q[0]);
  }
  uint16_t U16At(size_t at) const {
    Need(at, 2);
    const uint8_t* q = p + at;
    return be ? uint16_t(q[0] << 8 | q[1]) : uint16_t(q[1] << 8 | q[0]);
  }
  float F32At(size_t at) const {
    const uint32_t v = U32At(at);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
  }
  uint8_t U8() { Need(o, 1); return p[o++]; }
  uint16_t U16() { const uint16_t v = U16At(o); o += 2; return v; }
  uint32_t U32() { const uint32_t v = U32At(o); o += 4; return v; }
  int32_t I32() { return int32_t(U32()); }
  float F32() { const float v = F32At(o); o += 4; return v; }
  int64_t I64() {
    const uint64_t a = U32(), b = U32();
    return int64_t(be ? (a << 32 | b) : (b << 32 | a));
  }
  void Skip(size_t k) { Need(o, k); o += k; }
  std::string Str(size_t k) { Need(o, k); std::string s(reinterpret_cast<const char*>(p + o), k); o += k; return s; }
};

void PutU32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
void PutI64(Bytes& b, int64_t v) { for (int i = 0; i < 8; ++i) b.push_back(uint8_t(uint64_t(v) >> (8 * i))); }
void PutF32(Bytes& b, float f) { uint32_t v; std::memcpy(&v, &f, 4); PutU32(b, v); }
void SetU32(Bytes& b, size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + i] = uint8_t(v >> (8 * i)); }

float Half(uint16_t h) {
  const uint32_t s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
  float v;
  if (e == 0) v = std::ldexp(float(m), -24);
  else if (e == 31) v = m ? NAN : INFINITY;
  else v = std::ldexp(float(m | 1024), int(e) - 25);
  return s ? -v : v;
}
uint16_t ToHalf(float f) {
  uint32_t x;
  std::memcpy(&x, &f, 4);
  const uint32_t s = (x >> 16) & 0x8000;
  int e = int((x >> 23) & 255) - 127 + 15;
  uint32_t m = x & 0x7fffff;
  if (e <= 0) {
    if (e < -10) return uint16_t(s);
    m |= 0x800000;
    return uint16_t(s | (m >> (14 - e)));
  }
  if (e >= 31) return uint16_t(s | 0x7c00);
  return uint16_t(s | (uint32_t(e) << 10) | (m >> 13));
}

std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
bool EndsWith(const std::string& s, const std::string& end) {
  return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

uint32_t Crc32(const std::string& s) {
  static std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  uint32_t c = 0xFFFFFFFFu;
  for (unsigned char ch : s) c = table[(c ^ ch) & 255] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}
// Neversoft's name checksum: the CRC-32 of the lower-case name, not finally inverted.
uint32_t QbKey(const std::string& name) { return Crc32(Lower(name)) ^ 0xFFFFFFFFu; }

// ---------------------------------------------------------------------------------------------------------------
// Vectors

struct V3 {
  double x = 0, y = 0, z = 0;
  V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  V3 operator*(double k) const { return {x * k, y * k, z * k}; }
  V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
};
double Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double Length(const V3& a) { return std::sqrt(Dot(a, a)); }
V3 Normalized(const V3& a) { const double l = Length(a); return l > 1e-12 ? a * (1.0 / l) : V3{0, 0, 0}; }

struct M3 {
  double m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  V3 operator*(const V3& v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
  }
  M3 operator*(const M3& o) const {
    M3 r;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
    return r;
  }
};
// The smallest turn taking direction a to direction b.
M3 Turn(V3 a, V3 b) {
  a = Normalized(a);
  b = Normalized(b);
  const V3 v = Cross(a, b);
  const double c = Dot(a, b);
  M3 r;
  if (Length(v) < 1e-9 || c <= -1 + 1e-9) return r;
  const double vx[3][3] = {{0, -v.z, v.y}, {v.z, 0, -v.x}, {-v.y, v.x, 0}};
  double vx2[3][3];
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) vx2[i][j] = vx[i][0] * vx[0][j] + vx[i][1] * vx[1][j] + vx[i][2] * vx[2][j];
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) r.m[i][j] += vx[i][j] + vx2[i][j] / (1 + c);
  return r;
}
// Turn a segment (ga to gb) onto another (ra to rb); `scale`: also stretched along its length to the other's.
M3 SegmentFit(const V3& ga, const V3& gb, const V3& ra, const V3& rb, bool scale) {
  const V3 gd = gb - ga, rd = rb - ra;
  const M3 turn = Turn(gd, rd);
  if (!scale || Length(gd) < 1e-6) return turn;
  const V3 d = Normalized(gd);
  const double s = Length(rd) / Length(gd);
  M3 stretch;
  const double dv[3] = {d.x, d.y, d.z};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) stretch.m[i][j] = (i == j ? 1.0 : 0.0) + (s - 1) * dv[i] * dv[j];
  return turn * stretch;
}

// ---------------------------------------------------------------------------------------------------------------
// Images

struct Image {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;  // w * h * 4, rows top to bottom
};

void Unpack565(uint16_t v, uint8_t* c) {
  c[0] = uint8_t(((v >> 11) & 31) * 255 / 31);
  c[1] = uint8_t(((v >> 5) & 63) * 255 / 63);
  c[2] = uint8_t((v & 31) * 255 / 31);
}

// A DDS file (DXT1, DXT3, DXT5, or 32-bit uncompressed), its top mip.
Image DecodeDds(const uint8_t* d, size_t n) {
  if (n < 128 || std::memcmp(d, "DDS ", 4) != 0) Fail("a texture is not a DDS image");
  auto u32 = [&](size_t at) { return uint32_t(d[at]) | uint32_t(d[at + 1]) << 8 | uint32_t(d[at + 2]) << 16 | uint32_t(d[at + 3]) << 24; };
  Image img;
  img.h = int(u32(12));
  img.w = int(u32(16));
  if (img.w <= 0 || img.h <= 0 || img.w > 8192 || img.h > 8192) Fail("a texture has an odd size");
  const uint32_t pf_flags = u32(80), fourcc = u32(84), bits = u32(88);
  img.rgba.assign(size_t(img.w) * img.h * 4, 255);
  const uint8_t* src = d + 128;
  const size_t avail = n - 128;
  int kind = 0;  // 1 DXT1, 3 DXT3, 5 DXT5, 32 uncompressed
  if (pf_flags & 4) {
    if (fourcc == 0x31545844) kind = 1;
    else if (fourcc == 0x33545844) kind = 3;
    else if (fourcc == 0x35545844) kind = 5;
    else Fail("a texture's DDS format is not one the converter reads");
  } else if (bits == 32) {
    kind = 32;
  } else {
    Fail("a texture's DDS format is not one the converter reads");
  }
  if (kind == 32) {
    const uint32_t rm = u32(92), gm = u32(96), bm = u32(100), am = u32(104);
    if (avail < size_t(img.w) * img.h * 4) Fail("a texture ends early");
    auto chan = [](uint32_t px, uint32_t mask) -> uint8_t {
      if (!mask) return 255;
      int shift = 0;
      while (!((mask >> shift) & 1)) ++shift;
      return uint8_t((px & mask) >> shift);
    };
    for (size_t i = 0; i < size_t(img.w) * img.h; ++i) {
      const uint32_t px = uint32_t(src[i * 4]) | uint32_t(src[i * 4 + 1]) << 8 | uint32_t(src[i * 4 + 2]) << 16 |
                          uint32_t(src[i * 4 + 3]) << 24;
      img.rgba[i * 4] = chan(px, rm);
      img.rgba[i * 4 + 1] = chan(px, gm);
      img.rgba[i * 4 + 2] = chan(px, bm);
      img.rgba[i * 4 + 3] = am ? chan(px, am) : 255;
    }
    return img;
  }
  const int bw = (img.w + 3) / 4, bh = (img.h + 3) / 4;
  const size_t block = kind == 1 ? 8 : 16;
  if (avail < size_t(bw) * bh * block) Fail("a texture ends early");
  for (int by = 0; by < bh; ++by) {
    for (int bx = 0; bx < bw; ++bx) {
      const uint8_t* b = src + (size_t(by) * bw + bx) * block;
      uint8_t alpha[16];
      std::fill(alpha, alpha + 16, 255);
      if (kind == 3) {
        for (int i = 0; i < 16; ++i) alpha[i] = uint8_t(((b[i / 2] >> (4 * (i & 1))) & 15) * 17);
      } else if (kind == 5) {
        const int a0 = b[0], a1 = b[1];
        int pal[8] = {a0, a1};
        if (a0 > a1) for (int i = 1; i < 7; ++i) pal[i + 1] = ((7 - i) * a0 + i * a1) / 7;
        else { for (int i = 1; i < 5; ++i) pal[i + 1] = ((5 - i) * a0 + i * a1) / 5; pal[6] = 0; pal[7] = 255; }
        uint64_t bitsv = 0;
        for (int i = 0; i < 6; ++i) bitsv |= uint64_t(b[2 + i]) << (8 * i);
        for (int i = 0; i < 16; ++i) alpha[i] = uint8_t(pal[(bitsv >> (3 * i)) & 7]);
      }
      const uint8_t* c = kind == 1 ? b : b + 8;
      const uint16_t c0 = uint16_t(c[0] | c[1] << 8), c1 = uint16_t(c[2] | c[3] << 8);
      uint8_t pal[4][4];
      Unpack565(c0, pal[0]);
      Unpack565(c1, pal[1]);
      pal[0][3] = pal[1][3] = 255;
      if (c0 > c1 || kind != 1) {
        for (int k = 0; k < 3; ++k) {
          pal[2][k] = uint8_t((2 * pal[0][k] + pal[1][k]) / 3);
          pal[3][k] = uint8_t((pal[0][k] + 2 * pal[1][k]) / 3);
        }
        pal[2][3] = pal[3][3] = 255;
      } else {
        for (int k = 0; k < 3; ++k) pal[2][k] = uint8_t((pal[0][k] + pal[1][k]) / 2);
        pal[2][3] = 255;
        pal[3][0] = pal[3][1] = pal[3][2] = 0;
        pal[3][3] = 0;
      }
      const uint32_t idx = uint32_t(c[4]) | uint32_t(c[5]) << 8 | uint32_t(c[6]) << 16 | uint32_t(c[7]) << 24;
      for (int i = 0; i < 16; ++i) {
        const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
        if (x >= img.w || y >= img.h) continue;
        uint8_t* px = &img.rgba[(size_t(y) * img.w + x) * 4];
        const uint8_t* q = pal[(idx >> (2 * i)) & 3];
        px[0] = q[0]; px[1] = q[1]; px[2] = q[2];
        px[3] = kind == 1 ? q[3] : alpha[i];
      }
    }
  }
  return img;
}

// Resampled to w x h: an area average when smaller, bilinear when larger.
Image Resize(const Image& src, int w, int h) {
  Image out;
  out.w = w;
  out.h = h;
  out.rgba.assign(size_t(w) * h * 4, 0);
  const double sx = double(src.w) / w, sy = double(src.h) / h;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      double acc[4] = {0, 0, 0, 0};
      if (sx >= 1 && sy >= 1) {
        const int x0 = int(x * sx), x1 = std::max(x0 + 1, int((x + 1) * sx));
        const int y0 = int(y * sy), y1 = std::max(y0 + 1, int((y + 1) * sy));
        int count = 0;
        for (int yy = y0; yy < std::min(y1, src.h); ++yy)
          for (int xx = x0; xx < std::min(x1, src.w); ++xx, ++count)
            for (int k = 0; k < 4; ++k) acc[k] += src.rgba[(size_t(yy) * src.w + xx) * 4 + k];
        for (double& a : acc) a /= std::max(count, 1);
      } else {
        const double fx = std::clamp((x + 0.5) * sx - 0.5, 0.0, double(src.w - 1));
        const double fy = std::clamp((y + 0.5) * sy - 0.5, 0.0, double(src.h - 1));
        const int x0 = int(fx), y0 = int(fy), x1 = std::min(x0 + 1, src.w - 1), y1 = std::min(y0 + 1, src.h - 1);
        const double ax = fx - x0, ay = fy - y0;
        for (int k = 0; k < 4; ++k) {
          auto at = [&](int xx, int yy) { return double(src.rgba[(size_t(yy) * src.w + xx) * 4 + k]); };
          acc[k] = (at(x0, y0) * (1 - ax) + at(x1, y0) * ax) * (1 - ay) + (at(x0, y1) * (1 - ax) + at(x1, y1) * ax) * ay;
        }
      }
      for (int k = 0; k < 4; ++k) out.rgba[(size_t(y) * w + x) * 4 + k] = uint8_t(std::clamp(acc[k] + 0.5, 0.0, 255.0));
    }
  }
  return out;
}

// ---- block compression (the RB4 textures' formats) ----

uint16_t Pack565(const double* c) {
  const int r = std::clamp(int(c[0] * 31 / 255 + 0.5), 0, 31), g = std::clamp(int(c[1] * 63 / 255 + 0.5), 0, 63),
            b = std::clamp(int(c[2] * 31 / 255 + 0.5), 0, 31);
  return uint16_t(r << 11 | g << 5 | b);
}

// A BC1 colour block (4-colour mode) of 16 RGB pixels: the end points the box's corners along its main axis.
void EncodeBc1(const uint8_t px[16][4], uint8_t* out) {
  double mean[3] = {0, 0, 0};
  for (int i = 0; i < 16; ++i) for (int k = 0; k < 3; ++k) mean[k] += px[i][k] / 16.0;
  double cov[3][3] = {};
  for (int i = 0; i < 16; ++i)
    for (int a = 0; a < 3; ++a)
      for (int b = 0; b < 3; ++b) cov[a][b] += (px[i][a] - mean[a]) * (px[i][b] - mean[b]);
  double axis[3] = {1, 1, 1};
  for (int it = 0; it < 8; ++it) {
    double n[3] = {0, 0, 0};
    for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b) n[a] += cov[a][b] * axis[b];
    const double l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-9) break;
    for (int a = 0; a < 3; ++a) axis[a] = n[a] / l;
  }
  double lo = 1e9, hi = -1e9;
  for (int i = 0; i < 16; ++i) {
    double t = 0;
    for (int k = 0; k < 3; ++k) t += (px[i][k] - mean[k]) * axis[k];
    lo = std::min(lo, t);
    hi = std::max(hi, t);
  }
  double e0[3], e1[3];
  for (int k = 0; k < 3; ++k) {
    e0[k] = std::clamp(mean[k] + axis[k] * hi, 0.0, 255.0);
    e1[k] = std::clamp(mean[k] + axis[k] * lo, 0.0, 255.0);
  }
  uint16_t c0 = Pack565(e0), c1 = Pack565(e1);
  if (c0 < c1) std::swap(c0, c1);
  uint8_t p0[3], p1[3];
  Unpack565(c0, p0);
  Unpack565(c1, p1);
  double pal[4][3];
  for (int k = 0; k < 3; ++k) {
    pal[0][k] = p0[k];
    pal[1][k] = p1[k];
    pal[2][k] = (2.0 * p0[k] + p1[k]) / 3;
    pal[3][k] = (p0[k] + 2.0 * p1[k]) / 3;
  }
  uint32_t idx = 0;
  if (c0 != c1) {
    for (int i = 0; i < 16; ++i) {
      int best = 0;
      double bd = 1e18;
      for (int j = 0; j < 4; ++j) {
        double d = 0;
        for (int k = 0; k < 3; ++k) d += (px[i][k] - pal[j][k]) * (px[i][k] - pal[j][k]);
        if (d < bd) { bd = d; best = j; }
      }
      idx |= uint32_t(best) << (2 * i);
    }
  }
  out[0] = uint8_t(c0); out[1] = uint8_t(c0 >> 8); out[2] = uint8_t(c1); out[3] = uint8_t(c1 >> 8);
  for (int k = 0; k < 4; ++k) out[4 + k] = uint8_t(idx >> (8 * k));
}

// A BC4 block (8-value mode) of 16 values.
void EncodeBc4(const uint8_t v[16], uint8_t* out) {
  int a0 = 0, a1 = 255;
  for (int i = 0; i < 16; ++i) { a0 = std::max(a0, int(v[i])); a1 = std::min(a1, int(v[i])); }
  double pal[8] = {double(a0), double(a1)};
  for (int i = 1; i < 7; ++i) pal[i + 1] = ((7 - i) * a0 + i * a1) / 7.0;
  uint64_t bits = 0;
  if (a0 != a1) {
    for (int i = 0; i < 16; ++i) {
      int best = 0;
      for (int j = 1; j < 8; ++j) if (std::abs(v[i] - pal[j]) < std::abs(v[i] - pal[best])) best = j;
      bits |= uint64_t(best) << (3 * i);
    }
  }
  out[0] = uint8_t(a0); out[1] = uint8_t(a1);
  for (int k = 0; k < 6; ++k) out[2 + k] = uint8_t(bits >> (8 * k));
}

enum class BlockFormat { kBc1, kBc3, kBc4, kBc5 };

// An image (w x h, a multiple of 4 or padded by its edge) in one of the formats.
Bytes EncodeBlocks(const Image& img, BlockFormat format) {
  const int bw = std::max(1, (img.w + 3) / 4), bh = std::max(1, (img.h + 3) / 4);
  const size_t block = format == BlockFormat::kBc1 || format == BlockFormat::kBc4 ? 8 : 16;
  Bytes out(size_t(bw) * bh * block);
  for (int by = 0; by < bh; ++by) {
    for (int bx = 0; bx < bw; ++bx) {
      uint8_t px[16][4];
      for (int i = 0; i < 16; ++i) {
        const int x = std::min(bx * 4 + (i & 3), img.w - 1), y = std::min(by * 4 + (i >> 2), img.h - 1);
        std::memcpy(px[i], &img.rgba[(size_t(y) * img.w + x) * 4], 4);
      }
      uint8_t* o = &out[(size_t(by) * bw + bx) * block];
      uint8_t ch[16];
      switch (format) {
        case BlockFormat::kBc1: EncodeBc1(px, o); break;
        case BlockFormat::kBc3:
          for (int i = 0; i < 16; ++i) ch[i] = px[i][3];
          EncodeBc4(ch, o);
          EncodeBc1(px, o + 8);
          break;
        case BlockFormat::kBc4:
          for (int i = 0; i < 16; ++i) ch[i] = px[i][0];
          EncodeBc4(ch, o);
          break;
        case BlockFormat::kBc5:
          for (int i = 0; i < 16; ++i) ch[i] = px[i][0];
          EncodeBc4(ch, o);
          for (int i = 0; i < 16; ++i) ch[i] = px[i][1];
          EncodeBc4(ch, o + 8);
          break;
      }
    }
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Rock Band 4: the archive index (main_ps4.hdr) and its arks

int32_t NextKey(int32_t k) {
  // The game's LCG (C# int arithmetic, truncating division).
  const int32_t q = k / 0x1F31D;
  int32_t r = int32_t(uint32_t((k - q * 0x1F31D)) * 0x41A7u - uint32_t(q) * 0xB14u);
  if (r <= 0) r += 0x7FFFFFFF;
  return r;
}
Bytes Crypt(const uint8_t* body, size_t n, int32_t seed, uint8_t x) {
  Bytes out(n);
  int32_t k = NextKey(seed);
  for (size_t i = 0; i < n; ++i) {
    out[i] = uint8_t(body[i] ^ ((uint32_t(k) ^ x) & 0xFF));
    k = NextKey(k);
  }
  return out;
}

struct ArkEntry {
  int64_t offset = 0;
  std::string path;
  int32_t flags = 0;
  uint32_t size = 0;
};

struct ArkIndex {
  fs::path folder;  // where main_ps4.hdr and its arks are
  int32_t seed = 0;
  uint8_t x = 0;
  int32_t version = 0, unk = 0;
  Bytes guid;
  std::vector<uint32_t> sizes;
  std::vector<std::string> names;
  Bytes strings_blob;
  std::vector<ArkEntry> entries;
  Bytes tail;
  std::unordered_map<std::string, size_t> by_path;  // the last entry of each path (a patch's copy wins)

  void Read(const fs::path& hdr_path) {
    folder = hdr_path.parent_path();
    const Bytes h = ReadAll(hdr_path);
    if (h.size() < 8) Fail("the game's main_ps4.hdr is too short");
    seed = int32_t(uint32_t(h[0]) | uint32_t(h[1]) << 8 | uint32_t(h[2]) << 16 | uint32_t(h[3]) << 24);
    x = 0;
    Bytes p = Crypt(h.data() + 4, h.size() - 4, seed, 0);
    if (int32_t(uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24) == -11) {
      x = 0xFF;
      p = Crypt(h.data() + 4, h.size() - 4, seed, 0xFF);
    }
    Reader r(p, false);
    version = r.I32();
    unk = r.I32();
    guid.assign(p.begin() + 8, p.begin() + 24);
    r.Skip(16);
    r.I32();  // the number of arks
    const int32_t nsizes = r.I32();
    if (nsizes < 0 || nsizes > 4096) Fail("the game's main_ps4.hdr is not one this reads");
    for (int32_t i = 0; i < nsizes; ++i) sizes.push_back(r.U32());
    const int32_t nnames = r.I32();
    if (nnames != nsizes) Fail("the game's main_ps4.hdr is not one this reads");
    for (int32_t i = 0; i < nnames; ++i) names.push_back(r.Str(size_t(r.I32())));
    const size_t strings_start = r.o;
    const int32_t ns = r.I32();
    for (int32_t i = 0; i < ns; ++i) {
      const int32_t c = r.I32();
      for (int32_t j = 0; j < c; ++j) r.Skip(size_t(r.I32()));
    }
    strings_blob.assign(p.begin() + strings_start, p.begin() + r.o);
    const int32_t ne = r.I32();
    if (ne < 0 || ne > 10000000) Fail("the game's main_ps4.hdr is not one this reads");
    entries.reserve(size_t(ne));
    for (int32_t i = 0; i < ne; ++i) {
      ArkEntry e;
      e.offset = r.I64();
      e.path = r.Str(size_t(r.I32()));
      e.flags = r.I32();
      e.size = r.U32();
      by_path[e.path] = entries.size();
      entries.push_back(std::move(e));
    }
    tail.assign(p.begin() + r.o, p.end());
  }

  const ArkEntry* Find(const std::string& path) const {
    auto it = by_path.find("ps4/" + path);
    return it == by_path.end() ? nullptr : &entries[it->second];
  }
  bool Has(const std::string& path) const { return Find(path) != nullptr; }

  Bytes Load(const std::string& path) const {
    const ArkEntry* e = Find(path);
    if (!e) Fail("the game has no " + path);
#ifdef CHARACTER_MODS_TOOL
    if (const char* res = std::getenv("RB4_RES")) return ReadAll(fs::path(res) / path);  // extracted files
#endif
    int64_t off = e->offset;
    size_t ark = 0;
    while (ark < sizes.size() && off >= int64_t(sizes[ark])) off -= sizes[ark++];
    if (ark >= sizes.size()) Fail("the game's index points past its archives: " + path);
    std::ifstream f(folder / FromUtf8(names[ark]), std::ios::binary);
    if (!f) Fail("cannot read the game's " + names[ark]);
    f.seekg(off);
    Bytes data(e->size);
    if (e->size && !f.read(reinterpret_cast<char*>(data.data()), e->size)) Fail("cannot read " + path);
    return data;
  }

  // The index again, with `files` (game paths without "ps4/") in a new ark of its own (`ark_name`), its bytes `ark`.
  Bytes Rewritten(const std::vector<std::pair<std::string, Bytes>>& files, const std::string& ark_name,
                  Bytes& ark) const {
    uint64_t total = 0;
    for (uint32_t s : sizes) total += s;
    std::unordered_map<std::string, std::pair<int64_t, uint32_t>> place;
    for (const auto& [path, data] : files) {
      place["ps4/" + path] = {int64_t(total + ark.size()), uint32_t(data.size())};
      ark.insert(ark.end(), data.begin(), data.end());
      ark.resize((ark.size() + 15) & ~size_t(15), 0);
    }
    std::vector<ArkEntry> out = entries;
    size_t hit = 0;
    for (ArkEntry& e : out) {
      auto it = place.find(e.path);
      if (it == place.end()) continue;
      e.offset = it->second.first;
      e.size = it->second.second;
      ++hit;
    }
    if (hit < place.size()) Fail("a file to replace is not in the game's index");
    Bytes b;
    PutU32(b, uint32_t(version));
    PutU32(b, uint32_t(unk));
    b.insert(b.end(), guid.begin(), guid.end());
    PutU32(b, uint32_t(sizes.size() + 1));
    PutU32(b, uint32_t(sizes.size() + 1));
    for (uint32_t s : sizes) PutU32(b, s);
    PutU32(b, uint32_t(ark.size()));
    PutU32(b, uint32_t(names.size() + 1));
    for (const std::string& n : names) { PutU32(b, uint32_t(n.size())); b.insert(b.end(), n.begin(), n.end()); }
    PutU32(b, uint32_t(ark_name.size()));
    b.insert(b.end(), ark_name.begin(), ark_name.end());
    b.insert(b.end(), strings_blob.begin(), strings_blob.end());
    PutU32(b, uint32_t(out.size()));
    for (const ArkEntry& e : out) {
      PutI64(b, e.offset);
      PutU32(b, uint32_t(e.path.size()));
      b.insert(b.end(), e.path.begin(), e.path.end());
      PutU32(b, uint32_t(e.flags));
      PutU32(b, e.size);
    }
    b.insert(b.end(), tail.begin(), tail.end());
    Bytes file(4);
    SetU32(file, 0, uint32_t(seed));
    const Bytes enc = Crypt(b.data(), b.size(), seed, x);
    file.insert(file.end(), enc.begin(), enc.end());
    return file;
  }
};

// ---------------------------------------------------------------------------------------------------------------
// Rock Band 4: outfits, skeletons, meshes, textures

// An outfit's .char_ps4, read for its names in order: the textures of each material, then the meshes drawn with it.
struct Outfit {
  struct Material {
    std::vector<std::string> textures;  // game paths (".bmp_ps4" / ".png_ps4")
    std::vector<std::string> meshes;    // game paths ("x.fbx++mesh++y_ps4")
  };
  std::vector<Material> materials;
  std::string skeleton;  // game path (".skel_ps4")
  std::vector<std::string> AllMeshes() const {
    std::vector<std::string> all;
    for (const Material& m : materials) all.insert(all.end(), m.meshes.begin(), m.meshes.end());
    return all;
  }
};

Outfit ReadOutfit(const Bytes& data) {
  Outfit outfit;
  std::vector<std::string> strings;
  std::string cur;
  for (uint8_t c : data) {
    if (c >= 0x20 && c < 0x7f) { cur.push_back(char(c)); continue; }
    if (cur.size() >= 5) strings.push_back(cur);
    cur.clear();
  }
  if (cur.size() >= 5) strings.push_back(cur);
  bool mesh_last = true;
  for (const std::string& s : strings) {
    if (s.rfind("char/", 0) != 0) continue;
    const size_t m = s.find(".fbx::mesh::");
    if (m != std::string::npos) {
      if (outfit.materials.empty()) outfit.materials.emplace_back();
      // The file's name: lower case, a sub-object's ':' as '+' ("a.fbx::mesh::b:c" -> "a.fbx++mesh++b+c_ps4").
      std::string object = Lower(s.substr(m + 12));
      std::replace(object.begin(), object.end(), ':', '+');
      outfit.materials.back().meshes.push_back(Lower(s.substr(0, m)) + ".fbx++mesh++" + object + "_ps4");
      mesh_last = true;
    } else if (EndsWith(s, ".bmp") || EndsWith(s, ".png")) {
      if (mesh_last) outfit.materials.emplace_back();
      outfit.materials.back().textures.push_back(Lower(s) + "_ps4");
      mesh_last = false;
    } else if (EndsWith(s, ".skel")) {
      outfit.skeleton = Lower(s) + "_ps4";
    }
  }
  return outfit;
}

struct Skeleton {
  std::string path;                           // its own path, as written in it
  uint32_t version = 4;
  std::vector<int32_t> parents;               // the root is its own parent
  std::vector<std::array<float, 13>> locals;  // rotation, scale, translation (m), three ones
  std::vector<std::array<float, 12>> inverse; // the inverse bind matrices (4x3, cm)
  Bytes tail;                                 // what follows the names, kept as it is
  std::vector<std::string> names;
  std::vector<V3> joints;  // bind positions, cm
  int Find(const std::string& name) const {
    for (size_t i = 0; i < names.size(); ++i) if (names[i] == name) return int(i);
    return -1;
  }
};

Skeleton ReadRbSkeleton(const Bytes& d) {
  Reader r(d, false);
  Skeleton s;
  if (r.U32() != 1) Fail("a costume's skeleton is not one this reads");
  s.path = r.Str(r.U32());
  s.version = r.U32();
  const uint32_t count = r.U32();
  if (count > 1024) Fail("a costume's skeleton is not one this reads");
  for (uint32_t i = 0; i < count; ++i) s.parents.push_back(r.I32());
  r.Skip(4 * size_t(r.U32()));  // the children, made again when written
  const uint32_t nlocal = r.U32();
  for (uint32_t i = 0; i < nlocal; ++i) {
    std::array<float, 13> l{};
    for (float& f : l) f = r.F32();
    s.locals.push_back(l);
  }
  const uint32_t ninv = r.U32();
  for (uint32_t i = 0; i < ninv; ++i) {
    std::array<float, 12> raw{};
    for (float& f : raw) f = r.F32();
    s.inverse.push_back(raw);
    double m[4][3];
    for (int k = 0; k < 12; ++k) m[k / 3][k % 3] = raw[size_t(k)];
    // joint = -t * inverse(R) (row vectors): solve p * R = -t.
    const double a = m[0][0], b = m[0][1], c = m[0][2], dd = m[1][0], e = m[1][1], f = m[1][2], g = m[2][0], h = m[2][1],
                 k = m[2][2];
    const double det = a * (e * k - f * h) - b * (dd * k - f * g) + c * (dd * h - e * g);
    V3 p;
    if (std::abs(det) > 1e-12) {
      const double inv[3][3] = {{(e * k - f * h) / det, (c * h - b * k) / det, (b * f - c * e) / det},
                                {(f * g - dd * k) / det, (a * k - c * g) / det, (c * dd - a * f) / det},
                                {(dd * h - e * g) / det, (b * g - a * h) / det, (a * e - b * dd) / det}};
      const double t[3] = {-m[3][0], -m[3][1], -m[3][2]};
      p.x = t[0] * inv[0][0] + t[1] * inv[1][0] + t[2] * inv[2][0];
      p.y = t[0] * inv[0][1] + t[1] * inv[1][1] + t[2] * inv[2][1];
      p.z = t[0] * inv[0][2] + t[1] * inv[1][2] + t[2] * inv[2][2];
    }
    s.joints.push_back(p);
  }
  const uint32_t nnames = r.U32();
  for (uint32_t i = 0; i < nnames; ++i) s.names.push_back(r.Str(r.U32()));
  if (s.names.size() != s.joints.size() || s.names.size() != count || s.locals.size() != count)
    Fail("a costume's skeleton is not one this reads");
  s.tail.assign(d.begin() + ptrdiff_t(r.o), d.end());
  return s;
}

// The skeleton as the game's file: the children are each bone's offsets then lists (the root left out of its own),
// then the root.
Bytes WriteRbSkeleton(const Skeleton& s) {
  const size_t n = s.names.size();
  Bytes b;
  PutU32(b, 1);
  PutU32(b, uint32_t(s.path.size()));
  b.insert(b.end(), s.path.begin(), s.path.end());
  PutU32(b, s.version);
  PutU32(b, uint32_t(n));
  for (int32_t p : s.parents) PutU32(b, uint32_t(p));
  std::vector<uint32_t> children;
  std::vector<uint32_t> offsets;
  uint32_t root = 0;
  for (size_t i = 0; i < n; ++i) {
    offsets.push_back(uint32_t(n + 1 + children.size()));
    for (size_t j = 0; j < n; ++j)
      if (size_t(s.parents[j]) == i && j != i) children.push_back(uint32_t(j));
    if (s.parents[i] == int32_t(i) || s.parents[i] < 0) root = uint32_t(i);
  }
  offsets.push_back(uint32_t(n + 1 + children.size()));
  PutU32(b, uint32_t(offsets.size() + children.size() + 1));
  for (uint32_t v : offsets) PutU32(b, v);
  for (uint32_t v : children) PutU32(b, v);
  PutU32(b, root);
  PutU32(b, uint32_t(n));
  for (const auto& l : s.locals) for (float f : l) PutF32(b, f);
  PutU32(b, uint32_t(n));
  for (const auto& m : s.inverse) for (float f : m) PutF32(b, f);
  PutU32(b, uint32_t(n));
  for (const std::string& name : s.names) {
    PutU32(b, uint32_t(name.size()));
    b.insert(b.end(), name.begin(), name.end());
  }
  b.insert(b.end(), s.tail.begin(), s.tail.end());
  return b;
}

// The costume's skeleton with the head's face bones added (those under bone_head it lacks), as the head piece has
// them: so the costume's face moves with the game's face animations (blinks, lip-sync), which drive bones by name.
Skeleton WithFaceBones(Skeleton costume, const Skeleton& head) {
  const int head_bone = head.Find("bone_head");
  if (head_bone < 0 || costume.Find("bone_head") < 0) return costume;
  auto under_head = [&](int i) {
    for (int guard = 0; guard < 64 && i >= 0; ++guard) {
      if (i == head_bone) return true;
      if (head.parents[size_t(i)] == i) return false;
      i = head.parents[size_t(i)];
    }
    return false;
  };
  for (size_t i = 0; i < head.names.size(); ++i) {
    if (int(i) == head_bone || !under_head(int(i)) || costume.Find(head.names[i]) >= 0) continue;
    const int parent = costume.Find(head.names[size_t(head.parents[i])]);
    if (parent < 0) continue;  // its parent is added first (the head's order is parents first)
    costume.parents.push_back(parent);
    costume.locals.push_back(head.locals[i]);
    costume.inverse.push_back(head.inverse[i]);
    costume.names.push_back(head.names[i]);
    costume.joints.push_back(head.joints[i]);
  }
  return costume;
}

constexpr size_t kMeshHeader = 8 + 20 + 5 + 12;  // magic, version, vertex type, counts, flags, three values
constexpr size_t kMeshVertices = kMeshHeader + 16;

// A mesh of the game's with nothing drawn: every vertex at one point under the floor, on one bone.
Bytes HiddenMesh(Bytes d) {
  if (d.size() < kMeshVertices || std::memcmp(d.data(), "HXMESH", 6) != 0) Fail("a mesh to hide is not one this reads");
  const uint32_t nv = uint32_t(d[20]) | uint32_t(d[21]) << 8 | uint32_t(d[22]) << 16 | uint32_t(d[23]) << 24;
  if (kMeshVertices + size_t(nv) * 64 > d.size()) Fail("a mesh to hide is not one this reads");
  for (uint32_t i = 0; i < nv; ++i) {
    uint8_t* v = &d[kMeshVertices + size_t(i) * 64];
    const float pos[3] = {0.0f, -500.0f, 0.0f};
    std::memcpy(v, pos, 12);
    const uint16_t w[4] = {65535, 0, 0, 0};
    std::memcpy(v + 52, w, 8);
    std::memset(v + 60, 0, 4);
  }
  return d;
}

struct RbTexture {
  Bytes raw;
  size_t data_start = 0;                 // where the first mip's length is
  std::vector<std::pair<int, int>> mips;
  std::vector<size_t> sizes;
  size_t footer_start = 0;
  uint32_t usage = 0;                     // 0 colour, 3 normal, 4 smoothness, 6 pbr, 7 mask
  BlockFormat Format(size_t mip) const {
    const int w = std::max(mips[mip].first, 4), h = std::max(mips[mip].second, 4);
    const size_t bpb = sizes[mip] / std::max<size_t>(1, size_t(w / 4) * (h / 4));
    if (bpb == 8) return usage == 0 ? BlockFormat::kBc1 : BlockFormat::kBc4;
    if (bpb == 16) return usage == 0 ? BlockFormat::kBc3 : BlockFormat::kBc5;
    Fail("a costume texture is in a format this does not write");
  }
};

RbTexture ReadRbTexture(Bytes raw) {
  RbTexture t;
  Reader r(raw, false);
  r.o = 8 + 0x3c;
  t.usage = r.U32();
  r.o = 8 + 0x7c;
  const uint32_t n = r.U32();
  if (n == 0 || n > 16) Fail("a costume texture is not one this reads");
  for (uint32_t i = 0; i < n; ++i) {
    const int w = r.I32(), h = r.I32();
    r.Skip(12);
    t.mips.emplace_back(w, h);
  }
  r.U32();
  t.data_start = r.o;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t size = r.U32();
    r.Skip(size);
    t.sizes.push_back(size);
  }
  t.footer_start = r.o;
  t.raw = std::move(raw);
  for (size_t i = 0; i < n; ++i) t.Format(i);  // checks each mip's format
  return t;
}

// The texture again with every mip made by `make(w, h)` (an image of that size, encoded in the mip's format).
Bytes WriteRbTexture(const RbTexture& t, const std::function<Image(int, int)>& make) {
  Bytes out(t.raw.begin(), t.raw.begin() + t.data_start);
  for (size_t i = 0; i < t.mips.size(); ++i) {
    const int w = t.mips[i].first, h = t.mips[i].second;
    const Bytes enc = EncodeBlocks(make(std::max(w, 1), std::max(h, 1)), t.Format(i));
    if (enc.size() != t.sizes[i]) Fail("a costume texture's size came out wrong");
    PutU32(out, uint32_t(enc.size()));
    out.insert(out.end(), enc.begin(), enc.end());
  }
  out.insert(out.end(), t.raw.begin() + t.footer_start, t.raw.end());
  return out;
}

Image Solid(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  Image img;
  img.w = w;
  img.h = h;
  img.rgba.resize(size_t(w) * h * 4);
  for (size_t i = 0; i < size_t(w) * h; ++i) {
    img.rgba[i * 4] = r; img.rgba[i * 4 + 1] = g; img.rgba[i * 4 + 2] = b; img.rgba[i * 4 + 3] = a;
  }
  return img;
}

// ---------------------------------------------------------------------------------------------------------------
// Guitar Hero World Tour: the rocker's bones

// The bone names of the Guitar Hero rocker skeleton that have a Rock Band 4 counterpart (sides are added).
struct BoneName {
  const char* gh;
  const char* rb;
};
constexpr BoneName kCentreBones[] = {
    {"Control_Root", "bone_pelvis"}, {"Bone_Pelvis", "bone_pelvis"}, {"Bone_Stomach_Lower", "bone_spine1"},
    {"Bone_Stomach_Upper", "bone_spine2"}, {"Bone_Chest", "bone_spine3"}, {"Bone_Neck", "bone_neck"},
    {"Bone_Head", "bone_head"},
};
constexpr BoneName kSideBones[] = {
    {"Collar", "clavicle"}, {"Bicep", "upperArm"}, {"Twist_Bicep_Top", "upperTwist1"},
    {"Twist_Bicep_Mid", "upperTwist2"}, {"Forearm", "foreArm"}, {"Twist_Wrist", "foreTwist2"}, {"Palm", "hand"},
    {"Thigh", "thigh"}, {"Twist_Thigh", "thighTwist"}, {"Knee", "knee"}, {"Ankle", "ankle"}, {"Toe", "toe"},
    {"Split_Ass", "pelvis"},
    {"Hand_Index_Base", "index01"}, {"Hand_Index_Mid", "index02"}, {"Hand_Index_Top", "index03"},
    {"Hand_Middle_Base", "middlefinger01"}, {"Hand_Middle_Mid", "middlefinger02"}, {"Hand_Middle_Top", "middlefinger03"},
    {"Hand_Ring_Base", "ringfinger01"}, {"Hand_Ring_Mid", "ringfinger02"}, {"Hand_Ring_Top", "ringfinger03"},
    {"Hand_Pinkey_Base", "pinky01"}, {"Hand_Pinkey_Mid", "pinky02"}, {"Hand_Pinkey_Top", "pinky03"},
    {"Hand_Thumb_Base", "thumb01"}, {"Hand_Thumb_Mid", "thumb02"}, {"Hand_Thumb_Top", "thumb03"},
};
// The face's bones (Guitar Hero's full names) and the Rock Band 4 head's.
constexpr BoneName kFaceBones[] = {
    {"Bone_Jaw", "bone_jaw"},
    {"Bone_Eye_L", "bone_eye_L"}, {"Bone_Eye_R", "bone_eye_R"},
    {"Bone_Eyelid_Upper_L", "bone_upperEyelid_mid_L"}, {"Bone_Eyelid_Upper_R", "bone_upperEyelid_mid_R"},
    {"Bone_Eyelid_Lower_L", "bone_lowerEyelid_mid_L"}, {"Bone_Eyelid_Lower_R", "bone_lowerEyelid_mid_R"},
    {"Bone_Brow_L", "bone_brow_mid_L"}, {"Bone_Brow_R", "bone_brow_mid_R"},
    {"Bone_Brow_Mid_L", "bone_brow_in2_L"}, {"Bone_Brow_Mid_R", "bone_brow_in2_R"},
    {"Bone_Cheek_L", "bone_cheek_mid_L"}, {"Bone_Cheek_R", "bone_cheek_mid_R"},
    {"Bone_Cheek_Upper_L", "bone_upperCheek_mid_L"}, {"Bone_Cheek_Upper_R", "bone_upperCheek_mid_R"},
    {"Bone_Mouth_L", "bone_upperlip_corner_L"}, {"Bone_Mouth_R", "bone_upperlip_corner_R"},
    {"Bone_Lip_Upper_Mid", "bone_upperlip_mid"}, {"Bone_Lip_Lower_Mid", "bone_lowerlip_mid"},
    {"Bone_Lip_Upper_L", "bone_upperlip_L"}, {"Bone_Lip_Upper_R", "bone_upperlip_R"},
    {"Bone_Lip_Lower_L", "bone_lowerlip_L"}, {"Bone_Lip_Lower_R", "bone_lowerlip_R"},
    {"Bone_Lip_Upper_Corner_L", "bone_upperlip_corner_L"}, {"Bone_Lip_Upper_Corner_R", "bone_upperlip_corner_R"},
    {"Bone_Lip_Lower_Corner_L", "bone_lowerlip_corner_L"}, {"Bone_Lip_Lower_Corner_R", "bone_lowerlip_corner_R"},
    {"Bone_Nostrils", "bone_nose_MID"}, {"Bone_Tongue", "bone_tongue2"},
};
// Where a Rock Band 4 bone missing from a costume's skeleton goes instead.
constexpr BoneName kRbFallback[] = {
    {"upperTwist1", "upperArm"}, {"upperTwist2", "upperArm"}, {"foreTwist2", "foreArm"}, {"thighTwist", "thigh"},
    {"toe", "ankle"}, {"index01", "hand"}, {"index02", "index01"}, {"index03", "index02"},
    {"middlefinger01", "hand"}, {"middlefinger02", "middlefinger01"}, {"middlefinger03", "middlefinger02"},
    {"ringfinger01", "hand"}, {"ringfinger02", "ringfinger01"}, {"ringfinger03", "ringfinger02"},
    {"pinky01", "hand"}, {"pinky02", "pinky01"}, {"pinky03", "pinky02"},
    {"thumb01", "hand"}, {"thumb02", "thumb01"}, {"thumb03", "thumb02"},
};

struct GhSkeleton {
  std::vector<uint32_t> keys;     // name checksums
  std::vector<int> parents;       // -1: root
  std::vector<V3> joints;         // bind positions, cm (Guitar Hero axes are Rock Band 4's)
  std::unordered_map<uint32_t, int> by_key;
  int Find(const std::string& name) const {
    auto it = by_key.find(QbKey(name));
    return it == by_key.end() ? -1 : it->second;
  }
};

GhSkeleton ReadGhSkeleton(const Bytes& d) {
  Reader r(d, true);
  const uint32_t count = r.U16At(6);
  if (count == 0 || count > 512) Fail("the mod's skeleton is not one this reads");
  uint32_t offs[8];
  for (int i = 0; i < 8; ++i) offs[i] = r.U32At(16 + 4 * size_t(i));
  GhSkeleton s;
  for (uint32_t i = 0; i < count; ++i) {
    s.keys.push_back(r.U32At(offs[0] + 4 * size_t(i)));
    s.by_key[s.keys.back()] = int(i);
  }
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t parent = r.U32At(offs[1] + 4 * size_t(i));
    auto it = s.by_key.find(parent);
    s.parents.push_back(parent == 0 || it == s.by_key.end() || it->second == int(i) ? -1 : it->second);
  }
  for (uint32_t i = 0; i < count; ++i) {
    // The bind matrix (4x4, row vectors); the joint is its inverse's translation row.
    double m[4][4];
    for (int a = 0; a < 4; ++a)
      for (int b = 0; b < 4; ++b) m[a][b] = r.F32At(offs[5] + 64 * size_t(i) + 4 * size_t(a * 4 + b));
    // Rigid: inverse = [R^T, -t R^T].
    const double t[3] = {m[3][0], m[3][1], m[3][2]};
    V3 p;
    p.x = -(t[0] * m[0][0] + t[1] * m[0][1] + t[2] * m[0][2]);
    p.y = -(t[0] * m[1][0] + t[1] * m[1][1] + t[2] * m[1][2]);
    p.z = -(t[0] * m[2][0] + t[1] * m[2][1] + t[2] * m[2][2]);
    s.joints.push_back(p * 100.0);
  }
  return s;
}

// ---------------------------------------------------------------------------------------------------------------
// Guitar Hero World Tour: the PC scene (.skin.xen) and texture dictionary (.tex.xen)

struct GhVertex {
  V3 pos, normal;  // cm, Rock Band 4 axes
  double u = 0, v = 0;
  double w[3] = {1, 0, 0};
  uint8_t bones[3] = {0, 0, 0};
};
struct GhMesh {
  std::vector<uint32_t> samples;  // its material's textures (checksums), in order
  uint32_t texture = 0;           // the diffuse one (0: none found), chosen once the textures are read
  std::vector<GhVertex> vertices;
  std::vector<std::array<uint32_t, 3>> triangles;
};

std::vector<GhMesh> ReadGhScene(const Bytes& d) {
  if (d.size() < 64 || d[4] != 0xFA || d[5] != 0xAA) Fail("a model of the mod is compressed or not a PC model");
  Reader r(d, true);
  r.o = 32;
  // Materials: their texture samples (the diffuse map among them, chosen later).
  const size_t mats_start = r.o;
  const uint8_t mat_version = r.U8();
  r.U8();
  const uint16_t mat_count = r.U16();
  const uint32_t mats_size = r.U32();
  r.Skip(8);
  std::unordered_map<uint32_t, std::vector<uint32_t>> samples;
  if (mat_version > 3) {
    for (uint16_t i = 0; i < mat_count; ++i) {
      const size_t start = r.o;
      const uint32_t checksum = r.U32();
      r.U32();
      r.Skip(104);
      r.U32();  // template
      r.U32();
      r.U32(); r.U32(); r.U32(); r.U32();  // vertex and pixel shader properties
      const uint32_t tex_count = r.U32();
      const uint32_t tex_start = r.U32();
      r.U32();
      const uint32_t size = r.U32();
      if (size < 16 || start + size > d.size()) Fail("a model's material is not one this reads");
      for (uint32_t t = 0; t < std::min<uint32_t>(tex_count, 16); ++t)
        samples[checksum].push_back(r.U32At(start + tex_start + 4 * size_t(t)));
      r.o = start + size;
    }
  }
  r.o = mats_start + mats_size;
  if (r.U32() == 0xBABEFACE) r.Skip(r.U32());
  else r.o = (mats_start + mats_size + 127) & ~size_t(127);
  // The scene.
  const size_t scene = r.o;
  r.Skip(48 + 4 + 8 + 4 + 4 + 4);
  r.U32();  // mesh indices
  r.U32();  // sMesh count
  r.U32();
  r.Skip(16 + 8);
  const uint32_t sector_count = r.U32();
  const uint32_t off_sector = r.U32();
  const uint32_t off_geom = r.U32();
  r.U32();
  r.U32();
  const uint32_t off_smesh = r.U32();
  if (sector_count > 100000) Fail("a model is not one this reads");
  std::vector<uint32_t> sector_flags;
  for (uint32_t i = 0; i < sector_count; ++i) sector_flags.push_back(r.U32At(scene + off_sector + 96 * size_t(i) + 8));
  std::vector<GhMesh> meshes;
  size_t geom = scene + off_geom;
  for (uint32_t s = 0; s < sector_count; ++s) {
    if (sector_flags[s] & 0x20) continue;
    const uint32_t first = r.U32At(geom + 4 + 8 + 4 + 32 + 24);
    const int32_t count = int32_t(r.U32At(geom + 4 + 8 + 4 + 32 + 24 + 4));
    geom += 96;
    for (int32_t k = 0; k < count; ++k) {
      Reader m(d, true);
      m.o = scene + off_smesh + 112 * (size_t(first) + size_t(k));
      m.Skip(16);
      const size_t off_uvs = scene + m.U32();
      m.Skip(8);
      m.U32();  // UV length
      m.U32();
      const uint32_t flags = m.U32();
      m.U8(); m.U8(); m.U8();
      const uint8_t stride = m.U8();
      m.Skip(8);
      const uint32_t material = m.U32();
      m.Skip(12);
      const uint16_t face_count = m.U16();
      const uint16_t vertex_count = m.U16();
      m.Skip(8);
      m.U32();
      m.U32();
      const size_t off_faces = scene + m.U32();
      const int32_t starter = m.I32();
      m.U32();
      const uint32_t face_type = m.U32();
      if (!(flags & (1u << 7)) || starter < 0) continue;  // not skinned: no bones to follow
      GhMesh mesh;
      if (auto it = samples.find(material); it != samples.end()) mesh.samples = it->second;
      // Weighted vertices: pieces of 1, 2 or 3 bones each.
      Reader v(d, true);
      v.o = scene + size_t(starter) + 16;
      v.U32();
      const uint32_t pieces = v.U32() + v.U32() + v.U32();
      for (uint32_t p = 0; p < pieces && mesh.vertices.size() < vertex_count; ++p) {
        const uint32_t n = v.U32();
        uint8_t bones[4] = {v.U8(), v.U8(), v.U8(), v.U8()};
        v.Skip(8);
        for (uint32_t i = 0; i < n; ++i) {
          float x[3][4];
          for (auto& row : x) for (float& f : row) f = v.F32();
          const float wu = v.F32(), wv = v.F32();
          GhVertex gv;
          gv.pos = V3{x[0][0], x[1][0], x[2][0]} * 100.0;
          gv.normal = Normalized(V3{x[0][1], x[1][1], x[2][1]});
          gv.w[0] = wu;
          gv.w[1] = wv;
          gv.w[2] = 1.0 - wu - wv;
          double sum = 0;
          for (double& w : gv.w) { w = std::max(w, 0.0); sum += w; }
          for (double& w : gv.w) w = sum > 1e-9 ? w / sum : 1.0 / 3;
          std::copy(bones, bones + 3, gv.bones);
          mesh.vertices.push_back(gv);
        }
      }
      if (mesh.vertices.size() != vertex_count) Fail("a model's vertices are not as its header says");
      // UVs: the first set, in each vertex's UV record.
      const bool compressed = (flags & ((1u << 16) | (1u << 18) | (1u << 20) | (1u << 22))) != 0;
      const bool color = (flags & (1u << 4)) != 0, post = (flags & (1u << 14)) != 0;
      for (uint16_t i = 0; i < vertex_count; ++i) {
        size_t at = off_uvs + 32 + size_t(stride) * i;
        if (color) at += 4;
        if (post) at += 4;
        if (compressed) {
          mesh.vertices[i].u = Half(r.U16At(at));
          mesh.vertices[i].v = Half(r.U16At(at + 2));
        } else {
          mesh.vertices[i].u = r.F32At(at);
          mesh.vertices[i].v = r.F32At(at + 4);
        }
      }
      // Faces.
      Reader f(d, true);
      f.o = off_faces + 32;
      std::vector<uint16_t> idx(face_count);
      for (uint16_t& i : idx) i = f.U16();
      auto add = [&](uint32_t a, uint32_t b, uint32_t c) {
        if (a == b || b == c || a == c) return;
        if (a >= vertex_count || b >= vertex_count || c >= vertex_count) Fail("a model's faces are not as its header says");
        mesh.triangles.push_back({a, b, c});
      };
      if (face_type == 6) {
        std::vector<uint16_t> strip;
        auto flush = [&] {
          for (size_t j = 2; j < strip.size(); ++j) {
            if (j % 2 == 0) add(strip[j - 2], strip[j - 1], strip[j]);
            else add(strip[j - 2], strip[j], strip[j - 1]);
          }
          strip.clear();
        };
        for (uint16_t i : idx) {
          if (i == 0x7FFF) flush();
          else strip.push_back(i);
        }
        flush();
      } else if (face_type == 4) {
        for (size_t j = 0; j + 2 < idx.size(); j += 3) add(idx[j], idx[j + 1], idx[j + 2]);
      } else if (face_type == 13) {
        for (size_t j = 0; j + 3 < idx.size(); j += 4) {
          add(idx[j], idx[j + 1], idx[j + 2]);
          add(idx[j], idx[j + 2], idx[j + 3]);
        }
      } else {
        Fail("a model's faces are of a kind this does not read");
      }
      meshes.push_back(std::move(mesh));
    }
  }
  return meshes;
}

// The texture dictionary's images, by name checksum.
std::map<uint32_t, Image> ReadGhTextures(const Bytes& d) {
  std::map<uint32_t, Image> out;
  if (d.size() < 28 || d[0] != 0xFA || d[1] != 0xCE) Fail("a texture file of the mod is compressed or not a PC one");
  Reader r(d, true);
  const uint16_t count = r.U16At(6);
  r.o = r.U32At(8);
  for (uint16_t i = 0; i < count; ++i) {
    const size_t start = r.o;
    const uint8_t version = r.U8();
    const uint8_t header = r.U8();
    if (version != 10 || header < 40) Fail("a texture file of the mod is not a PC one");
    r.U8();
    r.U8();
    const uint32_t key = r.U32();
    r.o = start + 28;
    const uint32_t off = r.U32(), size = r.U32();
    r.o = start + header;
    if (off + uint64_t(size) > d.size()) Fail("a texture file of the mod ends early");
    if (size >= 4 && std::memcmp(&d[off], "DDS ", 4) == 0) {
      out[key] = DecodeDds(&d[off], size);
    } else if (size >= 8 && std::memcmp(&d[off], "\x89PNG", 4) == 0) {
      int w = 0, h = 0, n = 0;
      stbi_uc* px = stbi_load_from_memory(&d[off], int(size), &w, &h, &n, 4);
      if (!px) Fail("a PNG texture of the mod could not be read");
      Image img;
      img.w = w;
      img.h = h;
      img.rgba.assign(px, px + size_t(w) * h * 4);
      stbi_image_free(px);
      out[key] = std::move(img);
    }
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// character.ini

struct Ini {
  std::map<std::string, std::vector<std::string>> values;  // "section.key" (lower case) -> its values in order
  std::string Get(const std::string& key) const {
    auto it = values.find(key);
    return it == values.end() || it->second.empty() ? std::string() : it->second.front();
  }
};
Ini ReadIni(const fs::path& path) {
  Ini ini;
  std::ifstream f(path, std::ios::binary);
  std::string line, section;
  while (std::getline(f, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
    size_t s = 0;
    while (s < line.size() && (line[s] == ' ' || line[s] == '\t' || uint8_t(line[s]) >= 0xEF)) ++s;
    line = line.substr(s);
    if (line.empty() || line[0] == ';' || line[0] == '#') continue;
    if (line[0] == '[') { section = Lower(line.substr(1, line.find(']') - 1)); continue; }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = Lower(line.substr(0, eq)), value = line.substr(eq + 1);
    while (!key.empty() && key.back() == ' ') key.pop_back();
    while (!value.empty() && value.front() == ' ') value.erase(value.begin());
    ini.values[section + "." + key].push_back(value);
  }
  return ini;
}

// The file in `root` (any depth) whose name is `name`, case ignored.
fs::path FindFile(const fs::path& root, const std::string& name) {
  std::error_code ec;
  const std::string want = Lower(name);
  for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (it->is_regular_file(ec) && Lower(Utf8(it->path().filename())) == want) return it->path();
  }
  return {};
}

// The mod's models (Mesh= lines, else every .skin.xen) and skeleton (Skeleton=, else the one not for drums).
struct ModFiles {
  fs::path ini;
  std::vector<fs::path> skins;
  fs::path skeleton;
};
ModFiles FindModFiles(const fs::path& folder) {
  ModFiles m;
  m.ini = FindFile(folder, "character.ini");
  if (m.ini.empty()) Fail("no character.ini");
  const Ini ini = ReadIni(m.ini);
  auto it = ini.values.find("characterinfo.mesh");
  if (it != ini.values.end()) {
    for (const std::string& mesh : it->second) {
      std::string name = mesh.substr(mesh.find_last_of("/\\") == std::string::npos ? 0 : mesh.find_last_of("/\\") + 1);
      const fs::path p = FindFile(folder, name + ".xen");
      if (p.empty()) Fail("the model " + name + " is missing");
      m.skins.push_back(p);
    }
  }
  if (m.skins.empty()) {
    std::error_code ec;
    for (auto e = fs::recursive_directory_iterator(folder, ec); !ec && e != fs::recursive_directory_iterator(); e.increment(ec))
      if (EndsWith(Lower(Utf8(e->path().filename())), ".skin.xen")) m.skins.push_back(e->path());
    std::sort(m.skins.begin(), m.skins.end());
  }
  if (m.skins.empty()) Fail("no .skin.xen model");
  const std::string skel = ini.Get("characterinfo.skeleton");
  if (!skel.empty()) m.skeleton = FindFile(folder, skel + ".ske.xen");
  if (m.skeleton.empty()) {
    std::error_code ec;
    for (auto e = fs::recursive_directory_iterator(folder, ec); !ec && e != fs::recursive_directory_iterator(); e.increment(ec)) {
      const std::string n = Lower(Utf8(e->path().filename()));
      if (EndsWith(n, ".ske.xen") && n.find("drummer") == std::string::npos) { m.skeleton = e->path(); break; }
    }
  }
  if (m.skeleton.empty()) Fail("no .ske.xen skeleton (mods using the game's own skeleton cannot be fitted)");
  return m;
}

// ---------------------------------------------------------------------------------------------------------------
// Costumes

// The costumes characters take, in the order given out: none worn by the game's ready-made characters.
// Each gender's own first (the two genders' versions of a costume often share a colour map), then the shared ones.
constexpr const char* kFemaleCostumes[] = {
    "glam_glittertard", "costume_halfandhalf", "punk_overalls", "punk_furflannel", "bodysuit_leather",
    "costume_masseffect", "costume_neonwarrior", "costume_metalpope", "costume_cosmonaut",
};
constexpr const char* kMaleCostumes[] = {
    "costume_neonwarrior", "costume_metalpope", "costume_cosmonaut", "costume_archer", "bodysuit_leather",
    "costume_masseffect", "glam_glittertard", "costume_halfandhalf", "punk_overalls", "punk_furflannel",
};
// The head and hair no ready-made character uses, hidden for custom characters of that gender.
constexpr const char* kFemaleHidden[] = {"char/musician/outfit/head/female/head_06/head_06.char_ps4",
                                         "char/musician/outfit/hair/female/hair_messyshort/hair_messyshort.char_ps4"};
constexpr const char* kMaleHidden[] = {"char/musician/outfit/head/male/head_07/head_07.char_ps4",
                                       "char/musician/outfit/hair/male/hair_messyshort/hair_messyshort.char_ps4"};

std::string OutfitPath(bool male, const std::string& costume) {
  return std::string("char/musician/outfit/costume/") + (male ? "male/" : "female/") + costume + "/" + costume + ".char_ps4";
}

// What a costume becomes: its model (`mesh`), its colour map and the other textures of that material, its skeleton,
// and its other meshes to hide.
struct CostumePlan {
  std::string mesh;
  std::string color;
  std::vector<std::string> textures;  // the material's others
  std::vector<std::string> hidden;
  std::string skeleton;
  std::set<std::string> Files() const {
    std::set<std::string> f(hidden.begin(), hidden.end());
    f.insert(mesh);
    f.insert(color);
    f.insert(textures.begin(), textures.end());
    f.insert(skeleton);
    return f;
  }
};

bool IsColor(const std::string& tex) {
  const std::string l = Lower(tex);
  return l.find("_color.") != std::string::npos || l.find("_basecolor.") != std::string::npos ||
         l.find("_diff.") != std::string::npos;
}

std::optional<CostumePlan> PlanCostume(const ArkIndex& index, bool male, const std::string& costume) {
  const std::string outfit_path = OutfitPath(male, costume);
  if (!index.Has(outfit_path)) return std::nullopt;
  const Outfit outfit = ReadOutfit(index.Load(outfit_path));
  if (outfit.skeleton.empty() || !index.Has(outfit.skeleton)) return std::nullopt;
  // The material drawn with the biggest colour map of the costume's own (not the body's skin).
  const Outfit::Material* main = nullptr;
  std::string main_color;
  uint64_t best = 0;
  for (const Outfit::Material& m : outfit.materials) {
    if (m.meshes.empty()) continue;
    for (const std::string& t : m.textures) {
      if (t.find("/outfit/skin/") != std::string::npos || !IsColor(t) || !index.Has(t)) continue;
      const ArkEntry* e = index.Find(t);
      if (e->size > best) { best = e->size; main = &m; main_color = t; }
    }
  }
  if (!main) return std::nullopt;
  CostumePlan plan;
  plan.skeleton = outfit.skeleton;
  plan.color = main_color;
  plan.mesh = main->meshes.front();
  for (const std::string& mesh : main->meshes) {
    const std::string own = "++mesh++" + costume + "_ps4";
    if (EndsWith(mesh, own)) plan.mesh = mesh;
  }
  for (const std::string& t : main->textures)
    if (t != main_color && t.find("/outfit/skin/") == std::string::npos && index.Has(t)) plan.textures.push_back(t);
  for (const std::string& mesh : outfit.AllMeshes())
    if (mesh != plan.mesh && index.Has(mesh)) plan.hidden.push_back(mesh);
  if (!index.Has(plan.mesh)) return std::nullopt;
  return plan;
}

// ---------------------------------------------------------------------------------------------------------------
// One character, built into its costume's files

struct Fit {
  M3 a;
  V3 from, to;  // a vertex p goes to a * (p - from) + to
};

void BuildCharacter(const ArkIndex& index, const fs::path& folder, bool male, const CostumePlan& plan,
                    std::vector<std::pair<std::string, Bytes>>& files) {
  const ModFiles mod = FindModFiles(folder);
  const GhSkeleton gh = ReadGhSkeleton(ReadAll(mod.skeleton));
  // The costume's skeleton, with the face bones of the head every custom character of its gender wears (hidden).
  const std::string head_skeleton = std::string(male ? kMaleHidden[0] : kFemaleHidden[0]);
  const std::string head_skel_path = head_skeleton.substr(0, head_skeleton.size() - std::string(".char_ps4").size()) + ".skel_ps4";
  const Skeleton costume_skel = ReadRbSkeleton(index.Load(plan.skeleton));
  const Skeleton rb = index.Has(head_skel_path) ? WithFaceBones(costume_skel, ReadRbSkeleton(index.Load(head_skel_path)))
                                                : costume_skel;

  // The Rock Band 4 bone (an index of the costume's skeleton) of a Rock Band 4 name, through the fallbacks.
  auto rb_bone = [&](std::string name) {
    for (int guard = 0; guard < 8; ++guard) {
      const int i = rb.Find(name);
      if (i >= 0) return i;
      std::string next;
      const bool sided = name.size() > 7 && name[6] == '-' && (name[5] == 'L' || name[5] == 'R');
      const std::string base = sided ? name.substr(7) : name.substr(5);
      for (const BoneName& f : kRbFallback) if (base == f.gh) next = sided ? name.substr(0, 7) + f.rb : "bone_" + std::string(f.rb);
      if (next.empty()) break;
      name = next;
    }
    Fail("the costume's skeleton has no " + name);
  };
  // Each Guitar Hero bone's Rock Band 4 name (empty: none of its own).
  std::vector<std::string> rb_name(gh.keys.size());
  for (const BoneName& b : kCentreBones) { const int i = gh.Find(b.gh); if (i >= 0) rb_name[i] = b.rb; }
  for (const char* side : {"L", "R"}) {
    for (const BoneName& b : kSideBones) {
      const int i = gh.Find(std::string("Bone_") + b.gh + "_" + side);
      if (i < 0) continue;
      rb_name[i] = std::string(b.rb) == "pelvis" ? "bone_pelvis" : std::string("bone_") + side + "-" + b.rb;
    }
  }
  // The face's bones onto the head's (when the skeleton has them): they are what blinks and sings.
  std::vector<bool> face(gh.keys.size(), false);
  for (const BoneName& b : kFaceBones) {
    const int i = gh.Find(b.gh);
    if (i < 0 || rb.Find(b.rb) < 0) continue;
    rb_name[i] = b.rb;
    face[size_t(i)] = true;
  }
  // Bones without one go with their nearest ancestor that has one.
  std::vector<int> owner(gh.keys.size(), -1);  // the Guitar Hero bone whose Rock Band 4 bone it follows
  for (size_t i = 0; i < gh.keys.size(); ++i) {
    int j = int(i);
    for (int guard = 0; j >= 0 && rb_name[j].empty() && guard < 512; ++guard) j = gh.parents[j];
    owner[i] = j >= 0 && !rb_name[j].empty() ? j : gh.Find("Bone_Pelvis");
    if (owner[i] < 0) Fail("the mod's skeleton has no pelvis");
  }
  std::vector<int> target(gh.keys.size());
  for (size_t i = 0; i < gh.keys.size(); ++i) target[i] = rb_bone(rb_name[owner[i]]);
  // The Guitar Hero joint standing for each Rock Band 4 bone: the first bone mapped to it.
  std::map<int, int> counterpart;
  for (size_t i = 0; i < gh.keys.size(); ++i) {
    if (int(i) != owner[i]) continue;
    if (!counterpart.count(target[i]) && gh.Find("Control_Root") != int(i)) counterpart[target[i]] = int(i);
  }
  for (size_t i = 0; i < gh.keys.size(); ++i)
    if (!counterpart.count(target[i])) counterpart[target[i]] = owner[i];

  // Each bone's fit: by default moved by its joint's gap; legs, arms, hands and fingers turned onto Rock Band 4's.
  std::vector<Fit> fit(gh.keys.size());
  for (size_t i = 0; i < gh.keys.size(); ++i) {
    fit[i].from = gh.joints[counterpart[target[i]]];
    fit[i].to = rb.joints[target[i]];
  }
  // The face moves with the head as one piece, as before: its own shape kept, only its bones now the head's face bones
  // (bound where the game's head has them, so at rest nothing moves).
  if (const int head_gh = gh.Find("Bone_Head"); head_gh >= 0) {
    for (size_t i = 0; i < gh.keys.size(); ++i)
      if (face[i]) fit[i] = fit[size_t(head_gh)];
  }
  auto ghj = [&](const std::string& n) -> const V3* { const int i = gh.Find(n); return i >= 0 ? &gh.joints[i] : nullptr; };
  auto rbj = [&](const std::string& n) { return rb.joints[rb_bone(n)]; };
  auto set = [&](const std::string& n, const M3& a, const V3& from, const V3& to) {
    const int i = gh.Find(n);
    if (i < 0) return;
    fit[i].a = a;
    fit[i].from = from;
    fit[i].to = to;
  };
  for (const std::string s : {"L", "R"}) {
    const std::string rs = "bone_" + s + "-";
    const V3 *thigh = ghj("Bone_Thigh_" + s), *knee = ghj("Bone_Knee_" + s), *ankle = ghj("Bone_Ankle_" + s),
             *toe = ghj("Bone_Toe_" + s);
    if (thigh && knee && ankle && toe) {
      const M3 th = SegmentFit(*thigh, *knee, rbj(rs + "thigh"), rbj(rs + "knee"), true);
      const M3 sh = SegmentFit(*knee, *ankle, rbj(rs + "knee"), rbj(rs + "ankle"), true);
      const M3 ft = SegmentFit(*ankle, *toe, rbj(rs + "ankle"), rbj(rs + "toe"), false);
      set("Bone_Thigh_" + s, th, *thigh, rbj(rs + "thigh"));
      set("Bone_Twist_Thigh_" + s, th, *thigh, rbj(rs + "thigh"));
      set("Bone_Knee_" + s, sh, *knee, rbj(rs + "knee"));
      set("Bone_Ankle_" + s, ft, *ankle, rbj(rs + "ankle"));
      set("Bone_Toe_" + s, ft, *ankle, rbj(rs + "ankle"));
    }
    const V3 *collar = ghj("Bone_Collar_" + s), *bicep = ghj("Bone_Bicep_" + s), *forearm = ghj("Bone_Forearm_" + s),
             *palm = ghj("Bone_Palm_" + s), *middle = ghj("Bone_Hand_Middle_Base_" + s);
    if (collar && bicep && forearm && palm) {
      // The collarbone turned only, fixed at the shoulder: lengths differ much between games.
      const M3 cl = SegmentFit(*collar, *bicep, rbj(rs + "clavicle"), rbj(rs + "upperArm"), false);
      const M3 ua = SegmentFit(*bicep, *forearm, rbj(rs + "upperArm"), rbj(rs + "foreArm"), true);
      const M3 fa = SegmentFit(*forearm, *palm, rbj(rs + "foreArm"), rbj(rs + "hand"), true);
      set("Bone_Collar_" + s, cl, *bicep, rbj(rs + "upperArm"));
      for (const char* n : {"Bicep", "Twist_Bicep_Top", "Twist_Bicep_Mid"})
        set(std::string("Bone_") + n + "_" + s, ua, *bicep, rbj(rs + "upperArm"));
      for (const char* n : {"Forearm", "Twist_Wrist"}) set(std::string("Bone_") + n + "_" + s, fa, *forearm, rbj(rs + "foreArm"));
      if (middle) {
        const M3 hd = SegmentFit(*palm, *middle, rbj(rs + "hand"), rbj(rs + "middlefinger01"), false);
        set("Bone_Palm_" + s, hd, *palm, rbj(rs + "hand"));
      }
      const std::pair<const char*, const char*> fingers[] = {
          {"Index", "index"}, {"Middle", "middlefinger"}, {"Ring", "ringfinger"}, {"Pinkey", "pinky"}, {"Thumb", "thumb"}};
      for (const auto& [gf, rf] : fingers) {
        const std::string g = std::string("Bone_Hand_") + gf + "_";
        const V3 *b0 = ghj(g + "Base_" + s), *b1 = ghj(g + "Mid_" + s), *b2 = ghj(g + "Top_" + s);
        if (!b0 || !b1 || !b2) continue;
        const V3 r0 = rbj(rs + rf + "01"), r1 = rbj(rs + rf + "02"), r2 = rbj(rs + rf + "03");
        set(g + "Base_" + s, SegmentFit(*b0, *b1, r0, r1, true), *b0, r0);
        set(g + "Mid_" + s, SegmentFit(*b1, *b2, r1, r2, true), *b1, r1);
        set(g + "Top_" + s, SegmentFit(*b1, *b2, r1, r2, false), *b2, r2);
      }
    }
  }

  // The mod's models and textures.
  std::vector<GhMesh> meshes;
  std::map<uint32_t, Image> textures;
  for (const fs::path& skin : mod.skins) {
    std::vector<GhMesh> m = ReadGhScene(ReadAll(skin));
    meshes.insert(meshes.end(), std::make_move_iterator(m.begin()), std::make_move_iterator(m.end()));
    std::string tex_name = Utf8(skin.filename());
    tex_name = tex_name.substr(0, tex_name.size() - std::string(".skin.xen").size()) + ".tex.xen";
    const fs::path tex = FindFile(folder, tex_name);
    if (!tex.empty()) for (auto& [k, img] : ReadGhTextures(ReadAll(tex))) textures.emplace(k, std::move(img));
  }
  if (meshes.empty()) Fail("the mod's models have no skinned mesh");
  // Each mesh's diffuse map: its material's first texture that is not a normal map (mostly blue, red and green
  // about half).
  auto normal_map = [](const Image& img) {
    double sum[3] = {0, 0, 0};
    const size_t n = size_t(img.w) * img.h, step = std::max<size_t>(1, n / 4096);
    size_t count = 0;
    for (size_t i = 0; i < n; i += step, ++count) for (int k = 0; k < 3; ++k) sum[k] += img.rgba[i * 4 + k];
    for (double& v : sum) v /= std::max<size_t>(count, 1);
    return sum[2] > 190 && std::abs(sum[0] - 128) < 40 && std::abs(sum[1] - 128) < 40;
  };
  for (GhMesh& m : meshes) {
    for (uint32_t key : m.samples) {
      auto it = textures.find(key);
      if (it == textures.end()) continue;
      if (!m.texture) m.texture = key;  // the first found, if all look like normal maps
      if (!normal_map(it->second)) { m.texture = key; break; }
    }
  }
  // The textures used, in one colour map: one column of rows (four or fewer), else two columns.
  std::vector<uint32_t> used;
  for (const GhMesh& m : meshes)
    if (textures.count(m.texture) && std::find(used.begin(), used.end(), m.texture) == used.end()) used.push_back(m.texture);
  const int cols = used.size() <= 4 ? 1 : 2;
  const int rows = std::max<int>(1, int((used.size() + cols - 1) / cols));
  std::map<uint32_t, std::array<double, 4>> cell;  // x0, y0, w, h of the map
  for (size_t i = 0; i < used.size(); ++i)
    cell[used[i]] = {double(i % cols) / cols, double(i / cols) / rows, 1.0 / cols, 1.0 / rows};

  // Vertices fitted, in Rock Band 4's form.
  std::vector<V3> P, N;
  std::vector<std::array<double, 2>> UV;
  std::vector<std::array<double, 3>> W;
  std::vector<std::array<int, 3>> B;
  std::vector<std::array<uint32_t, 3>> T;
  for (const GhMesh& m : meshes) {
    const uint32_t base = uint32_t(P.size());
    auto c = cell.find(m.texture);
    for (const GhVertex& v : m.vertices) {
      V3 p, n;
      std::array<int, 3> b{};
      for (int k = 0; k < 3; ++k) {
        const int gi = std::min<int>(v.bones[k], int(gh.keys.size()) - 1);
        const Fit& f = fit[gi];
        p += (f.a * (v.pos - f.from) + f.to) * v.w[k];
        n += (f.a * v.normal) * v.w[k];
        b[k] = target[gi];
      }
      P.push_back(p);
      N.push_back(Normalized(n));
      double u = v.u, vv = v.v;
      if (c != cell.end()) {
        if (cols > 1) u = std::clamp(u, 0.0, 1.0);
        u = c->second[0] + u * c->second[2];
        vv = c->second[1] + std::clamp(vv, 0.0, 1.0) * c->second[3];
      } else {
        u = 0;
        vv = 0;
      }
      UV.push_back({u, vv});
      W.push_back({v.w[0], v.w[1], v.w[2]});
      B.push_back(b);
    }
    for (const auto& t : m.triangles) T.push_back({t[0] + base, t[1] + base, t[2] + base});
  }
  // Wound counter-clockwise outward as Rock Band 4 draws: a whole model turned when most of its faces are not.
  size_t against = 0;
  for (const auto& t : T) {
    const V3 fn = Cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]]);
    if (Dot(fn, N[t[0]] + N[t[1]] + N[t[2]]) < 0) ++against;
  }
  if (against * 2 > T.size()) for (auto& t : T) std::swap(t[1], t[2]);
  if (P.size() > 0xFFFFFF || T.empty()) Fail("the mod's model is empty or too big");

  // The mesh: the costume's header, these vertices and faces.
  const Bytes tmpl = index.Load(plan.mesh);
  if (tmpl.size() < kMeshVertices || std::memcmp(tmpl.data(), "HXMESH", 6) != 0) Fail("the costume's mesh is not one this reads");
  Bytes mesh(tmpl.begin(), tmpl.begin() + kMeshHeader);
  SetU32(mesh, 20, uint32_t(P.size()));
  SetU32(mesh, 24, uint32_t(T.size()));
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  for (const V3& p : P) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  const V3 centre = (lo + hi) * 0.5;
  double radius = 0;
  for (const V3& p : P) radius = std::max(radius, Length(p - centre));
  PutF32(mesh, float(centre.x)); PutF32(mesh, float(centre.y)); PutF32(mesh, float(centre.z)); PutF32(mesh, float(radius));
  for (size_t i = 0; i < P.size(); ++i) {
    uint8_t rec[64] = {};
    const float pos[3] = {float(P[i].x), float(P[i].y), float(P[i].z)};
    std::memcpy(rec, pos, 12);
    const V3 n = N[i];
    V3 tan = Normalized(Cross(n, std::abs(n.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0}));
    const V3 bit = Cross(n, tan) * -1.0;
    const V3 vecs[3] = {n, tan, bit};
    for (int k = 0; k < 3; ++k) {
      const int16_t s[4] = {int16_t(std::lround(std::clamp(vecs[k].x, -1.0, 1.0) * 32767)),
                            int16_t(std::lround(std::clamp(vecs[k].y, -1.0, 1.0) * 32767)),
                            int16_t(std::lround(std::clamp(vecs[k].z, -1.0, 1.0) * 32767)), 0};
      std::memcpy(rec + 12 + 8 * k, s, 8);
    }
    const uint16_t one = ToHalf(1.0f);
    for (int k = 0; k < 4; ++k) std::memcpy(rec + 36 + 2 * k, &one, 2);
    const uint16_t uv[4] = {ToHalf(float(UV[i][0])), ToHalf(float(UV[i][1])), ToHalf(float(UV[i][0])), ToHalf(float(UV[i][1]))};
    std::memcpy(rec + 44, uv, 8);
    int32_t wq[4] = {int32_t(std::lround(W[i][0] * 65535)), int32_t(std::lround(W[i][1] * 65535)),
                     int32_t(std::lround(W[i][2] * 65535)), 0};
    wq[0] += 65535 - (wq[0] + wq[1] + wq[2]);
    const uint16_t w16[4] = {uint16_t(std::clamp(wq[0], 0, 65535)), uint16_t(wq[1]), uint16_t(wq[2]), 0};
    std::memcpy(rec + 52, w16, 8);
    for (int k = 0; k < 3; ++k) rec[60 + k] = uint8_t(B[i][k]);
    mesh.insert(mesh.end(), rec, rec + 64);
  }
  for (const auto& t : T) for (uint32_t v : t) PutU32(mesh, v);
  files.emplace_back(plan.mesh, std::move(mesh));
  if (rb.names.size() > costume_skel.names.size()) files.emplace_back(plan.skeleton, WriteRbSkeleton(rb));

  // The colour map; the material's other maps made plain (no tint masks, a flat normal, a matte finish).
  const RbTexture color = ReadRbTexture(index.Load(plan.color));
  Image atlas;
  {
    const int aw = color.mips[0].first, ah = color.mips[0].second;
    atlas = Solid(aw, ah, 128, 128, 128, 255);
    for (const auto& [key, rect] : cell) {
      const int x0 = int(rect[0] * aw), y0 = int(rect[1] * ah), w = int(rect[2] * aw), h = int(rect[3] * ah);
      const Image part = Resize(textures.at(key), w, h);
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
          uint8_t* d = &atlas.rgba[(size_t(y0 + y) * aw + x0 + x) * 4];
          std::memcpy(d, &part.rgba[(size_t(y) * w + x) * 4], 3);
          d[3] = 255;
        }
    }
  }
  files.emplace_back(plan.color, WriteRbTexture(color, [&](int w, int h) { return Resize(atlas, w, h); }));
  for (const std::string& path : plan.textures) {
    const RbTexture t = ReadRbTexture(index.Load(path));
    uint8_t a = 0, b = 0;
    if (t.usage == 3) { a = 128; b = 128; }        // normal: flat
    else if (t.usage == 4) { a = 70; }             // smoothness
    else if (t.usage == 6) { a = 110; b = 0; }     // pbr
    else if (t.usage == 0) { a = 128; b = 128; }   // another colour map: grey
    files.emplace_back(path, WriteRbTexture(t, [&](int w, int h) { return Solid(w, h, a, b, t.usage == 0 ? 128 : 0, 255); }));
  }
  for (const std::string& path : plan.hidden) files.emplace_back(path, HiddenMesh(index.Load(path)));
  (void)male;
}

// The main menu's dark gradient (a 1920-wide quad drawn with ui/shared/black_gradient_mask) covers only the middle
// 16:9 of an ultrawide picture, its edge showing: the quad is folded to a point, so nothing is drawn.
bool FoldMenuGradient(Bytes& scene) {
  const std::string text(scene.begin(), scene.end());
  const size_t shader = text.find("ui/shared/black_gradient_mask.sgraph");
  if (shader == std::string::npos) return false;
  const size_t name_at = text.find("mesh_inline_", shader);
  if (name_at == std::string::npos) return false;
  const std::string name = text.substr(name_at, text.find(".mesh", name_at) + 5 - name_at);
  const size_t def = text.find(name, name_at + name.size());
  const size_t mesh = def == std::string::npos ? std::string::npos : text.find("HXMESH", def);
  if (mesh == std::string::npos || mesh + kMeshVertices > scene.size()) return false;
  Reader r(scene, false);
  const uint32_t type = r.U32At(mesh + 16), nv = r.U32At(mesh + 20);
  constexpr size_t kStride = 80;  // vertex type 2: five vec4s, the position first
  if (type != 2 || nv != 4 || mesh + kMeshVertices + nv * kStride > scene.size()) return false;
  for (uint32_t i = 0; i < nv; ++i) std::memset(&scene[mesh + kMeshVertices + i * kStride], 0, 12);
  return true;
}

// The names of the scene block whose strings start at the first "root" from `from` (their count is just before), each
// with its number: the block's data gives names by number. Empty when there are none.
std::unordered_map<std::string, uint32_t> BlockNames(const std::string& text, const Reader& r, size_t from) {
  std::unordered_map<std::string, uint32_t> names;
  size_t o = text.find(std::string("root\0", 5), from);
  if (o == std::string::npos || o < 4) return names;
  const uint32_t count = r.U32At(o - 4);
  for (uint32_t i = 0; i < count; ++i) {
    const size_t end = text.find('\0', o);
    if (end == std::string::npos) return {};
    names.emplace(text.substr(o, end - o), i);
    o = end + 1;
  }
  return names;
}

// "Get More Songs" on the main menu (its section button_3) opens the PlayStation Store, which is not there: taken off
// the menu. The button is disabled (the state the game gives a closed section's items, so the cursor passes over it)
// and put far below the screen, its submenu with it, and the sections under it (4 to 6) move up into its place, both
// where they rest and in the animation that opens and closes the sections. All of it or, should anything not be as
// expected, nothing.
bool HideMenuStore(Bytes& scene) {
  constexpr float kSpacing = 64, kAway = -5000;
  const std::string text(scene.begin(), scene.end());
  const Reader r(scene, false);
  const auto words = [](std::initializer_list<uint32_t> list) {
    std::string s;
    for (uint32_t v : list) for (int i = 0; i < 4; ++i) s.push_back(char(v >> (8 * i)));
    return s;
  };
  const std::string anim_name = "menu_configurations.propanim";
  const size_t anim = text.find("PropAnimResource" + words({uint32_t(anim_name.size())}) + anim_name);
  if (anim == std::string::npos) return false;
  const auto names = BlockNames(text, r, 0), anim_names = BlockNames(text, r, anim);
  if (!names.count("main_menu_store") || !anim_names.count("Transform") || !anim_names.count("z")) return false;

  std::vector<std::pair<size_t, float>> floats;  // where, and the new value
  size_t disabled = 0;
  for (uint32_t button = 3; button <= 6; ++button) {
    const auto name = names.find("button_" + std::to_string(button));
    if (name == names.end()) return false;
    const auto moved = [&](float z) { return button == 3 ? kAway : z + kSpacing; };
    // The object: its name, its id, then its components, the same for every section.
    const std::string components = words({6, 5, 2, 3, 4, 0});
    size_t at = text.find(words({name->second}));
    while (at != std::string::npos && text.compare(std::min(at + 8, text.size()), components.size(), components) != 0)
      at = text.find(words({name->second}), at + 1);
    if (at == std::string::npos) return false;
    const uint32_t id = r.U32At(at + 4);
    // Its transform: position, rotation, scale (1, 1, 1).
    const size_t scale = text.find(words({0x3F800000, 0x3F800000, 0x3F800000}), at);
    if (scale == std::string::npos || scale - at > 256) return false;
    const float z = r.F32At(scale - 16);
    if (z != -kSpacing * float(button - 1)) return false;
    floats.emplace_back(scale - 16, moved(z));
    if (button == 3) {
      // button.script's properties set on this button: button_text, then six bools, `disabled` the first.
      const std::string props = words({7, 11, 9, 9, 9, 9, 9, 9, 0, names.at("main_menu_store"), 0, 0});
      const size_t p = text.find(props, scale);
      if (p == std::string::npos || p - scale > 256) return false;
      disabled = p + 40;
    }
    // Its heights in the animation: seven keys (all closed, then each section open) before the track's target.
    const size_t target = text.find(words({1, id, anim_names.at("Transform"), 1, 0, 0, anim_names.at("z")}), anim);
    constexpr size_t kKeys = 7, kKey = 20;
    if (target == std::string::npos || r.U32At(target - kKeys * kKey - 4) != kKeys) return false;
    for (size_t k = 0; k < kKeys; ++k) {
      const size_t key = target - (kKeys - k) * kKey;
      if (r.F32At(key) != 10.0f * float(k)) return false;
      floats.emplace_back(key + 4, moved(r.F32At(key + 4)));
    }
  }
  for (const auto& [where, value] : floats) std::memcpy(&scene[where], &value, 4);
  scene[disabled] = 1;
  return true;
}

// ---- "RB4PC Settings" in the main menu's Settings, and its two pages ----

// A cached scene's own block: the strings that its data gives by number, the kinds of its parts in the order they
// are made, then the data. Its three sizes stand before it: all of it, up to the data, the data.
struct SceneBlock {
  Bytes before, after;
  std::vector<std::string> names;
  std::vector<uint32_t> kinds;
  std::vector<uint32_t> data;

  uint32_t Name(const std::string& name) {  // its number; added when it is not there
    const auto it = std::find(names.begin(), names.end(), name);
    if (it != names.end()) return uint32_t(it - names.begin());
    names.push_back(name);
    return uint32_t(names.size() - 1);
  }
  bool Has(const std::string& name) const { return std::find(names.begin(), names.end(), name) != names.end(); }
};
constexpr size_t Up8(size_t n) { return (n + 7) & ~size_t(7); }

bool ReadSceneBlock(const Bytes& file, SceneBlock& b) {
  const std::string text(file.begin(), file.end());
  const size_t root = text.find(std::string("root\0", 5));
  if (root == std::string::npos || root < 16) return false;
  const size_t start = root - 4;  // the strings' count
  const Reader r(file, false);
  const size_t all = r.U32At(start - 12), head = r.U32At(start - 8), rest = r.U32At(start - 4);
  if (all != head + rest || all < 16 || start + all - 4 > file.size()) return false;
  size_t o = root;
  for (uint32_t i = r.U32At(start); i > 0; --i) {
    const size_t end = text.find('\0', o);
    if (end == std::string::npos || end >= start + all) return false;
    b.names.push_back(text.substr(o, end - o));
    o = end + 1;
  }
  o = start + Up8(o - start);
  const uint32_t kinds = r.U32At(o);
  o += 4;
  if (size_t(kinds) * 4 > all || o + kinds * 4 > start + all) return false;
  for (uint32_t i = 0; i < kinds; ++i, o += 4) b.kinds.push_back(r.U32At(o));
  o = start + Up8(o - start);
  const size_t end = start + all - 4;
  if (o - start + 8 != head || end < o || (end - o) % 4 != 0) return false;
  for (; o < end; o += 4) b.data.push_back(r.U32At(o));
  b.before.assign(file.begin(), file.begin() + ptrdiff_t(start - 12));
  b.after.assign(file.begin() + ptrdiff_t(end), file.end());
  return true;
}

Bytes WriteSceneBlock(const SceneBlock& b) {
  Bytes body;
  const auto pad = [&] { body.resize(Up8(body.size()), 0); };
  PutU32(body, uint32_t(b.names.size()));
  for (const std::string& name : b.names) {
    body.insert(body.end(), name.begin(), name.end());
    body.push_back(0);
  }
  pad();
  PutU32(body, uint32_t(b.kinds.size()));
  for (uint32_t kind : b.kinds) PutU32(body, kind);
  pad();
  const uint32_t head = uint32_t(body.size() + 8);
  for (uint32_t word : b.data) PutU32(body, word);
  const uint32_t all = uint32_t(body.size() + 4);
  Bytes file = b.before;
  PutU32(file, all);
  PutU32(file, head);
  PutU32(file, all - head);
  file.insert(file.end(), body.begin(), body.end());
  file.insert(file.end(), b.after.begin(), b.after.end());
  return file;
}

uint32_t Word(float f) { uint32_t v; std::memcpy(&v, &f, 4); return v; }
float Number(uint32_t v) { float f; std::memcpy(&f, &v, 4); return f; }

constexpr const char* kSettingsRow = "RB4PC Settings";
// The game's two pages that its menu has no way to: "Graphics" (kLayoutOptionsGraphics, 104) is our list of
// categories, "System Settings" (kLayoutOptionsSystemSettings, 21) the category chosen (RB4.exe's settings_page.cpp).
constexpr uint32_t kGraphicsAction = 0x18, kGraphicsLayout = 104, kSystemLayout = 21, kMainMenuLayout = 4;

// A row above Volume Controls in the main menu's Settings: the first of Get More Songs' four (hidden by HideMenuStore,
// which runs before), its parent, clip planes, place and its heights in the animation those of a row of Settings, the
// others one row lower; what it opens is the game's Graphics page. All of it or nothing.
bool AddSettingsRow(Bytes& scene) {
  // Words of a small button's object, from its name.
  enum : size_t { kId = 1, kX = 0x1E, kZ = 0x1F, kParent = 0x26, kClipUp = 0x32, kClipDown = 0x33, kLabel = 0x41, kAction = 0x44 };
  enum : size_t { kSection = 0x44, kCount = 0x45, kItems = 0x46 };  // of a section's button
  constexpr float kRow = 44;
  SceneBlock b;
  if (!ReadSceneBlock(scene, b)) return false;
  const auto find = [&](const char* name) -> size_t {  // the object: its name, id, then its six components
    const auto it = std::find(b.names.begin(), b.names.end(), name);
    if (it == b.names.end()) return 0;
    const uint32_t n = uint32_t(it - b.names.begin());
    for (size_t i = 0; i + 80 < b.data.size(); ++i)
      if (b.data[i] == n && b.data[i + 2] == 6 && b.data[i + 3] == 5 && b.data[i + 4] == 2 && b.data[i + 5] == 3 && b.data[i + 6] == 4) return i;
    return 0;
  };
  size_t at[5];
  constexpr const char* kRows[] = {"button_sm_5_1", "button_sm_5_2", "button_sm_5_3", "button_sm_5_4", "button_sm_5_5"};
  for (size_t i = 0; i < 5; ++i) {
    at[i] = find(kRows[i]);
    if (!at[i] || Number(b.data[at[i] + kZ]) != -kRow * float(i) || Number(b.data[at[i] + kX]) != 4.0f * float(i)) return false;
  }
  const size_t ours = find("button_sm_3_1"), next = find("button_sm_3_2");
  const size_t settings = find("button_5"), store = find("button_3"), last = find("button_6");
  if (!ours || !next || !settings || !store || !last) return false;
  const uint32_t id = b.data[ours + kId];
  if (b.data[settings + kCount] != 5 || b.data[store + kCount] != 4) return false;
  if (b.data[settings + kItems] != b.data[at[0] + kId] || b.data[store + kItems] != id) return false;
  if (b.data[at[0] + kAction] != 0x0F) return false;  // kOptions_Volume

  // The heights in the animation (menu_configurations.propanim, after the scene's block): seven keys, all closed and
  // each section open, then what they move.
  const std::string rest(b.after.begin(), b.after.end());
  const Reader r(b.after, false);
  const size_t anim = rest.find("menu_configurations.propanim");
  if (anim == std::string::npos) return false;
  const auto words = BlockNames(rest, r, anim);
  if (!words.count("Transform") || !words.count("z")) return false;
  constexpr size_t kKeys = 7, kKey = 20, kOpen = 5;  // the sixth key: Settings open
  const auto keys = [&](size_t object) -> size_t {
    Bytes target;
    for (uint32_t v : {1u, b.data[object + kId], words.at("Transform"), 1u, 0u, 0u, words.at("z")}) PutU32(target, v);
    const size_t o = rest.find(std::string(target.begin(), target.end()), anim);
    return o == std::string::npos || r.U32At(o - kKeys * kKey - 4) != kKeys ? 0 : o - kKeys * kKey;
  };
  size_t rows[5];
  for (size_t i = 0; i < 5; ++i) if (!(rows[i] = keys(at[i]))) return false;
  const size_t our_keys = keys(ours), last_keys = keys(last);
  if (!our_keys || !last_keys) return false;
  float heights[6][kKeys];
  for (size_t i = 0; i < 5; ++i)
    for (size_t k = 0; k < kKeys; ++k) heights[i][k] = r.F32At(rows[i] + k * kKey + 4);
  for (size_t k = 0; k < kKeys; ++k) heights[5][k] = heights[4][k] + (k == kOpen ? -kRow : 50.0f);
  const auto put = [&](size_t where, float value) { std::memcpy(&b.after[where], &value, 4); };
  for (size_t k = 0; k < kKeys; ++k) {
    put(our_keys + k * kKey + 4, heights[0][k]);
    for (size_t i = 0; i < 5; ++i) put(rows[i] + k * kKey + 4, heights[i + 1][k]);
  }
  put(last_keys + kOpen * kKey + 4, r.F32At(last_keys + kOpen * kKey + 4) - kRow);

  // The row, clipped below by the section as the first one was; that one is clipped by ours now, by the plane our
  // row has of its own (the one its second row was clipped by).
  const uint32_t own_plane = b.data[next + kClipDown];
  for (size_t k : {size_t(kParent), size_t(kClipUp), size_t(kClipDown)}) b.data[ours + k] = b.data[at[0] + k];
  b.data[at[0] + kClipDown] = own_plane;
  b.data[ours + kLabel] = b.Name(kSettingsRow);
  b.data[ours + kAction] = kGraphicsAction;
  for (size_t i = 0; i < 5; ++i) {
    b.data[at[i] + kX] = Word(4.0f * float(i + 1));
    b.data[at[i] + kZ] = Word(-kRow * float(i + 1));
  }
  // From the store's list into Settings', as its first. The later place first: the other stays where it is.
  const auto take = [&] {
    b.data[store + kCount] = 3;
    b.data.erase(b.data.begin() + ptrdiff_t(store + kItems));
  };
  const auto give = [&] {
    b.data[settings + kCount] = 6;
    b.data.insert(b.data.begin() + ptrdiff_t(settings + kItems), id);
  };
  if (store > settings) take(), give(); else give(), take();
  scene = WriteSceneBlock(b);
  return true;
}

// "Quit Game" at the bottom of the main menu, from Get More Songs' section (after HideMenuStore, which put it away):
// below Training where it rests and in the animation, and chosen again. Its own items stay away, closed: RB4.exe closes
// the game when a section with this configuration is chosen (quit_prompt.cpp). All of it or nothing.
constexpr const char* kQuitItem = "Quit Game";
constexpr const char* kQuitConfiguration = "rb4pc_quit_game";
bool AddQuitItem(Bytes& scene) {
  // Words of a section's button, from its name, and the heights between sections: closed, and under an open one's four items.
  enum : size_t { kId = 1, kZ = 0x1F, kLabel = 0x41, kDisabled = 0x42, kConfiguration = 0x44 };
  constexpr float kSpacing = 64, kOpenSpacing = 244;
  SceneBlock b;
  if (!ReadSceneBlock(scene, b)) return false;
  for (const char* name : {"button_3", "button_6", "main_menu_store", "third_open"}) if (!b.Has(name)) return false;
  const auto find = [&](const char* name) -> size_t {  // as in AddSettingsRow
    const uint32_t n = b.Name(name);
    for (size_t i = 0; i + 80 < b.data.size(); ++i)
      if (b.data[i] == n && b.data[i + 2] == 6 && b.data[i + 3] == 5 && b.data[i + 4] == 2 && b.data[i + 5] == 3 && b.data[i + 6] == 4) return i;
    return 0;
  };
  const size_t ours = find("button_3"), last = find("button_6");
  if (!ours || !last || b.data[ours + kLabel] != b.Name("main_menu_store") || b.data[ours + kDisabled] != 1 ||
      b.data[ours + kConfiguration] != b.Name("third_open"))
    return false;

  const std::string rest(b.after.begin(), b.after.end());
  const Reader r(b.after, false);
  const size_t anim = rest.find("menu_configurations.propanim");
  if (anim == std::string::npos) return false;
  const auto words = BlockNames(rest, r, anim);
  if (!words.count("Transform") || !words.count("z")) return false;
  constexpr size_t kKeys = 7, kKey = 20, kOpen = 6;  // the last key: Training open
  const auto keys = [&](size_t object) -> size_t {
    Bytes target;
    for (uint32_t v : {1u, b.data[object + kId], words.at("Transform"), 1u, 0u, 0u, words.at("z")}) PutU32(target, v);
    const size_t o = rest.find(std::string(target.begin(), target.end()), anim);
    return o == std::string::npos || r.U32At(o - kKeys * kKey - 4) != kKeys ? 0 : o - kKeys * kKey;
  };
  const size_t our_keys = keys(ours), last_keys = keys(last);
  if (!our_keys || !last_keys) return false;
  for (size_t k = 0; k < kKeys; ++k) {
    const float z = r.F32At(last_keys + k * kKey + 4) - (k == kOpen ? kOpenSpacing : kSpacing);
    std::memcpy(&b.after[our_keys + k * kKey + 4], &z, 4);
  }
  b.data[ours + kZ] = Word(Number(b.data[last + kZ]) - kSpacing);
  b.data[ours + kDisabled] = 0;
  b.data[ours + kLabel] = b.Name(kQuitItem);
  b.data[ours + kConfiguration] = b.Name(kQuitConfiguration);
  scene = WriteSceneBlock(b);
  return true;
}

// A page of our own from the game's page for a practice's speed: its list, its rows the Start menu's (checkboxes,
// sliders, headers and the rest), each of their parts bound to a column of the rows that RB4.exe fills in.
bool MakeSettingsPage(Bytes& scene, const std::string& section, const std::string& title) {
  SceneBlock b;
  if (!ReadSceneBlock(scene, b)) return false;
  const std::string item = "ui/practice/practice_speed_select_item.entity";
  for (const std::string& name : {item, std::string("speed_list"), std::string("screen_header"), std::string("UIListCom::PropertyBinding"), std::string("practice_select_speed")})
    if (!b.Has(name)) return false;
  const uint32_t item_name = b.Name(item);
  size_t list = 0, start = 0, end = 0;
  for (size_t i = 0; i + 8 < b.data.size(); ++i) {
    if (!list && b.data[i] == b.Name("speed_list") && b.data[i + 2] == 5) list = i;
    if (list && !start && b.data[i] == item_name) start = i;
    if (start && !end && b.data[i] == b.Name("screen_header") && b.data[i + 2] == 5) end = i;
  }
  if (!list || !start || end != start + 76) return false;

  constexpr uint32_t kVisible = 11;
  constexpr float kX = -470, kZ = 335, kScale = 1.25f;
  // Its place (three words, a rotation, a scale), 25 words after its name.
  const size_t place = list + 25;
  if (Number(b.data[place]) != -498.0f || Number(b.data[place + 6]) != 1.0f) return false;
  b.data[place] = Word(kX);
  b.data[place + 2] = Word(kZ);
  for (size_t i = 6; i < 9; ++i) b.data[place + i] = Word(kScale);

  struct Bound {
    uint32_t object;  // of the row's entity: 0 its root
    const char *part, *property, *column;
  };
  static constexpr Bound kBound[] = {
      {0, "RBOvershellListItemCom", "widget_type", "widget_type"},
      {0, "RBOvershellListItemCom", "active_status", "active_status"},
      {0, "RBOvershellListItemCom", "checkbox_checked", "checkbox_checked"},
      {0, "RBOvershellListItemCom", "slider_value", "slider_value"},
      {0, "RBOvershellListItemCom", "show_button_prompt", "show_button_prompt"},
      {0, "RBOvershellListItemCom", "button_action", "button_prompt_action"},
      {0x00010001, "Text", "localized_token", "token"},
      {0x001D0015, "Text", "localized_token", "token"},
      {0x001F0014, "Text", "localized_token", "token"},
      {0x00400031, "Text", "text", "value_text"},
      {0x00410032, "Text", "text", "value_text"},
  };
  std::vector<uint32_t> w = {b.Name("ui/overshell/list_item.entity"), 1, kVisible, 0, kVisible, kVisible, 0, 0, Word(46.0f), 0, 0, 0,
                             // How long it slides; the rows kept in sight above and below the cursor, a section's header too.
                             Word(0.1f), 1, 1, 2, 0, 2, 1, uint32_t(std::size(kBound))};
  for (const Bound& bound : kBound)
    w.insert(w.end(), {bound.object, b.Name(bound.part), 0, 1, 0, 0, b.Name(bound.property), b.Name(bound.column)});
  const uint32_t none = b.Name("");
  w.insert(w.end(), {~0u, 0, 0, 0, 0, 0, 0, Word(10.0f), none, 0, 0, 0, Word(10.0f), ~0u, ~0u, 0});
  // The header: its section, then the page's title.
  size_t header = 0;
  for (size_t i = end; i < b.data.size(); ++i) if (b.data[i] == b.Name("practice_select_speed")) { header = i; break; }
  if (!header || b.data[header - 2] != none) return false;
  b.data[header - 2] = b.Name(section);
  b.data[header] = b.Name(title);
  b.data.erase(b.data.begin() + ptrdiff_t(start), b.data.begin() + ptrdiff_t(end));
  b.data.insert(b.data.begin() + ptrdiff_t(start), w.begin(), w.end());
  // The game's options pages have the stage blurred behind all of them; this one blurred a strip of its list.
  size_t blur = 0;
  for (size_t i = 0; i + 90 < b.data.size() && !blur; ++i)
    if (b.data[i] == b.Name("blur") && b.data[i + 2] == 4 && b.data[i + 88] == Word(1000.0f) && b.data[i + 89] == Word(212.0f)) blur = i;
  if (!blur) return false;
  const std::pair<size_t, uint32_t> whole[] = {{22, Word(280.0f)}, {23, 0}, {30, 0}, {34, ~0u}, {39, Word(1101.454f)}, {47, 2}, {56, 0x100}, {86, 1}, {88, Word(1920.0f)}, {89, Word(1080.0f)}};
  for (const auto& [k, value] : whole) b.data[blur + k] = value;
  // One made for each binding, where the list's were: 5.
  const uint32_t binding = b.Name("UIListCom::PropertyBinding");
  const auto first = std::find(b.kinds.begin(), b.kinds.end(), binding);
  if (std::count(b.kinds.begin(), b.kinds.end(), binding) != 5) return false;
  b.kinds.insert(first, std::size(kBound) - 5, binding);
  scene = WriteSceneBlock(b);
  return true;
}

// Where Back goes from a page (RBUILayoutCom's layout and go_back_to_layout).
bool SetBack(Bytes& layout, uint32_t page, uint32_t from, uint32_t to) {
  Bytes was;
  for (uint32_t v : {page, from, 0u, 9u}) PutU32(was, v);
  const auto at = std::search(layout.begin(), layout.end(), was.begin(), was.end());
  if (at == layout.end()) return false;
  SetU32(layout, size_t(at - layout.begin()) + 4, to);
  return true;
}

// All that the settings are in the game's files, or nothing: `menu` is the main menu as changed so far.
bool AddSettings(const ArkIndex& index, Bytes& menu, std::vector<std::pair<std::string, Bytes>>& out) {
  const std::string from = "ui/practice/practice_speed_select.scene_ps4", back = "ui/options/options_system_settings.layout_ps4";
  const std::string pages[] = {"ui/options/options_graphics.scene_ps4", "ui/options/options_system_settings.scene_ps4"};
  for (const std::string& path : {from, back, pages[0], pages[1], std::string("ui/overshell/list_item.entity_ps4")})
    if (!index.Has(path)) return false;
  Bytes list = index.Load(from), page = list, layout = index.Load(back);
  // RB4.exe has the page's title be the chosen category's.
  if (!MakeSettingsPage(list, "mainmenu_settings", kSettingsRow) || !MakeSettingsPage(page, kSettingsRow, "rb4pc_category")) return false;
  if (!SetBack(layout, kSystemLayout, kMainMenuLayout, kGraphicsLayout)) return false;
  if (!AddSettingsRow(menu)) return false;
  out.emplace_back(pages[0], std::move(list));
  out.emplace_back(pages[1], std::move(page));
  out.emplace_back(back, std::move(layout));
  return true;
}

// ---- the Start menu: a page of the port's own ----

// The game's compiled scripts (.dta_dta_ps4): a byte 1, then nested arrays (an id, 16-bit count and line, the nodes).
struct Script {
  uint32_t type = 0;
  uint32_t value = 0;         // a number's four bytes
  std::string text;           // a symbol's, string's, variable's or directive's
  uint32_t id = 1;            // an array's
  uint16_t line = 1;
  std::vector<Script> nodes;
  bool IsArray() const { return type == 16 || type == 17 || type == 19; }  // ( ), { }, [ ]
  bool Is(const char* symbol) const { return type == 5 && text == symbol; }
  Script* Find(const char* symbol) {  // the first array in it headed by the symbol
    for (Script& n : nodes) if (n.IsArray() && !n.nodes.empty() && n.nodes[0].Is(symbol)) return &n;
    return nullptr;
  }
};
void ReadScriptArray(Reader& r, Script& a, int depth = 0) {
  if (depth > 64) Fail("a script is nested too deep");
  a.id = r.U32();
  const uint16_t count = r.U16();
  a.line = r.U16();
  a.nodes.resize(count);
  for (Script& n : a.nodes) {
    n.type = r.U32();
    if (n.IsArray()) ReadScriptArray(r, n, depth + 1);
    else if (n.type == 2 || n.type == 5 || n.type == 7 || n.type == 18 || (n.type >= 32 && n.type <= 37)) n.text = r.Str(r.U32());
    else if (n.type == 0 || n.type == 1 || n.type == 6 || n.type == 8 || n.type == 9) n.value = r.U32();
    else Fail("a script has a part this does not read");
  }
}
void WriteScriptArray(Bytes& b, const Script& a) {
  PutU32(b, a.id);
  PutU32(b, uint32_t(a.nodes.size()) | uint32_t(a.line) << 16);
  for (const Script& n : a.nodes) {
    PutU32(b, n.type);
    if (n.IsArray()) {
      WriteScriptArray(b, n);
    } else if (n.type == 2 || n.type == 5 || n.type == 7 || n.type == 18 || n.type >= 32) {
      PutU32(b, uint32_t(n.text.size()));
      b.insert(b.end(), n.text.begin(), n.text.end());
    } else {
      PutU32(b, n.value);
    }
  }
}
// A script from its text (whole numbers, symbols, 'symbols with spaces', $variables and the three brackets).
std::vector<Script> ParseScript(const char*& p, char end = 0) {
  std::vector<Script> out;
  for (;;) {
    while (*p == ' ' || *p == '\n') ++p;
    if (*p == end) {
      if (*p) ++p;
      return out;
    }
    Script n;
    if (*p == '(' || *p == '{' || *p == '[') {
      const char open = *p++;
      n.type = open == '(' ? 16 : open == '{' ? 17 : 19;
      n.nodes = ParseScript(p, open == '(' ? ')' : open == '{' ? '}' : ']');
    } else if (*p == '\'') {
      n.type = 5;
      for (++p; *p != '\''; ++p) n.text.push_back(*p);
      ++p;
    } else {
      while (!std::strchr(" \n(){}[]", *p)) n.text.push_back(*p++);  // strchr finds the text's end too
      if (n.text[0] == '$') {
        n.type = 2;
        n.text.erase(0, 1);
      } else if (std::isdigit(static_cast<unsigned char>(n.text.back())) && (n.text[0] == '-' || std::isdigit(static_cast<unsigned char>(n.text[0])))) {
        n.value = uint32_t(std::stoi(n.text));
        n.text.clear();
      } else {
        n.type = 5;
      }
    }
    out.push_back(std::move(n));
  }
}

// Our pages, more states of the menu (84 on: the game's go from 0 to 83). Its rows: rb4pc_song_speed is RB4.exe's
// (start_menu.cpp), which gives the speed's row its words. "overshell_return" is the game's own word for Return.
// The speed's row, whose words change, is any that is none of the others: it opens the speed's own state (85), where
// the list stands still and strumming or left and right change it, as the game's breakneck speed (its state 22).
constexpr const char* kStartMenuPage = R"(
(84
  (view {$this get_auto_list_view})
  (enter
    {if {rb4pc_stage_new}
      {$this setup_confirm_actions 'RB4PC Settings'
        ({rb4pc_song_speed} {rb4pc_autoplay} {rb4pc_stage 1} Gameplay Sound Visuals overshell_return)}})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      ('Autoplay: Off' {rb4pc_autoplay 1 {$this get_ui_list}})
      ('Autoplay: Everyone' {rb4pc_autoplay 1 {$this get_ui_list}})
      ('Autoplay: Guitar' {rb4pc_autoplay 1 {$this get_ui_list}})
      ('Autoplay: Bass' {rb4pc_autoplay 1 {$this get_ui_list}})
      ('Autoplay: Drums' {rb4pc_autoplay 1 {$this get_ui_list}})
      ('Autoplay: Vocals' {rb4pc_autoplay 1 {$this get_ui_list}})
      (Gameplay {$this show_state 86})
      (Sound {$this show_state 87})
      (Visuals {$this show_state 93})
      (overshell_return {if_else {$this in_song} {$this show_in_song_menu} {$this show_state kState_Options}})
      {if_else {rb4pc_stage_open $list_data {$this get_ui_list}}
        {$this show_state 95}
        {do {$this show_state 85} {rb4pc_song_speed 0 {$this get_ui_list}}}}}
    {$this trigger_select_effects})
  (on_cancel {if_else {$this in_song} {$this show_in_song_menu} {$this show_state kState_Options}} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kSongSpeedPage = R"(
(85
  (view {$this get_auto_list_view})
  (allows_uilist_scrolling FALSE)
  (allows_uilist_selection FALSE)
  (UI_BUTTON_DOWN_MSG
    {switch $action
      (kAction_Left {rb4pc_song_speed -5 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Up {rb4pc_song_speed -5 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Right {rb4pc_song_speed 5 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Down {rb4pc_song_speed 5 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Confirm {$this show_state 84} {$this trigger_select_effects})
      (kAction_Cancel {$this show_state 84} {$this trigger_select_effects})})))";
// The switches (start_menu.cpp and play_options.h have their numbers and words): one chosen turns the other way, its
// row changed where it is. No page is longer than the 7 rows a song's menu shows.
constexpr const char* kGameplayPage = R"(
(86
  (view {$this get_auto_list_view})
  (enter
    {$this setup_confirm_actions 'Gameplay'
      ({rb4pc_option 0} {rb4pc_option 1} {rb4pc_option 2} {rb4pc_option 3} {rb4pc_option 4}
       'More Options' overshell_return)})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (('Overdrive Gain: On' 'Overdrive Gain: Off') {rb4pc_option 0 {$this get_ui_list} 0})
      (('Overdrive in Practice: On' 'Overdrive in Practice: Off') {rb4pc_option 1 {$this get_ui_list} 1})
      (('Same Track Speed: On' 'Same Track Speed: Off') {rb4pc_option 2 {$this get_ui_list} 2})
      (('Start on Expert: On' 'Start on Expert: Off') {rb4pc_option 3 {$this get_ui_list} 3})
      (('Precision Mode: On' 'Precision Mode: Off') {rb4pc_option 4 {$this get_ui_list} 4})
      ('More Options' {$this show_state 96})
      (overshell_return {$this show_state 84})}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 84} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kMoreGameplayPage = R"(
(96
  (view {$this get_auto_list_view})
  (enter
    {$this setup_confirm_actions 'More Options'
      ({rb4pc_option 18} {rb4pc_option 17} {rb4pc_option 14} overshell_return)})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (('Two Guitars: On (no scores)' 'Two Guitars: Off') {rb4pc_option 18 {$this get_ui_list} 0})
      (('Rockudrama Disc Songs: On' 'Rockudrama Disc Songs: Off') {rb4pc_option 17 {$this get_ui_list} 1})
      (('Drunk Mode: On (no scores)' 'Drunk Mode: Off') {rb4pc_option 14 {$this get_ui_list} 2})
      (overshell_return {$this show_state 86})}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 86} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kSoundPage = R"(
(87
  (view {$this get_auto_list_view})
  (enter
    {$this setup_confirm_actions 'Sound'
      ({rb4pc_option 5} {rb4pc_option 6} {rb4pc_option 7} {rb4pc_option 8}
       overshell_return)})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (('Mute on Miss: On' 'Mute on Miss: Off') {rb4pc_option 5 {$this get_ui_list} 0})
      (('Overstrum Sound: On' 'Overstrum Sound: Off') {rb4pc_option 6 {$this get_ui_list} 1})
      (('Whammy Bend: On' 'Whammy Bend: Off') {rb4pc_option 7 {$this get_ui_list} 2})
      (('Menu Crowd: On' 'Menu Crowd: Off') {rb4pc_option 8 {$this get_ui_list} 3})
      (overshell_return {$this show_state 84})}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 84} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
// The HUD: all of it, or a piece of it, which has a page of its own (89; start_menu.cpp, HudOpen). A number of that page
// is changed in the state 90, as the song's speed in 85.
constexpr const char* kHudPage = R"(
(88
  (view {$this get_auto_list_view})
  (enter
    {$this setup_confirm_actions 'HUD'
      ({rb4pc_option 13} 'Crowd Meter' Score Stars 'Song Title' 'Solo Box' overshell_return)})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (('HUD: On' 'HUD: Off') {rb4pc_option 13 {$this get_ui_list} 0})
      ('Crowd Meter' {rb4pc_hud_open 0} {$this show_state 89})
      (Score {rb4pc_hud_open 1} {$this show_state 89})
      (Stars {rb4pc_hud_open 2} {$this show_state 89})
      ('Song Title' {rb4pc_hud_open 3} {$this show_state 89})
      ('Solo Box' {rb4pc_hud_open 4} {$this show_state 89})
      (overshell_return {$this show_state 93})}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 93} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kHudPiecePage = R"(
(89
  (view {$this get_auto_list_view})
  (enter
    {if {rb4pc_hud_new}
      {$this setup_confirm_actions 'HUD'
        ({rb4pc_hud_row 0} {rb4pc_hud_row 1} {rb4pc_hud_row 2} {rb4pc_hud_row 3} {rb4pc_hud_row 4}
         overshell_return)}})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (overshell_return {$this show_state 88})
      {if {rb4pc_hud_select $list_data {$this get_ui_list}} {$this show_state 90}}}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 88} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kHudMovePage = R"(
(90
  (view {$this get_auto_list_view})
  (allows_uilist_scrolling FALSE)
  (allows_uilist_selection FALSE)
  (UI_BUTTON_DOWN_MSG
    {switch $action
      (kAction_Left {rb4pc_hud_move 0 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Up {rb4pc_hud_move 1 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Right {rb4pc_hud_move 2 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Down {rb4pc_hud_move 3 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Confirm {rb4pc_hud_move 4 {$this get_ui_list}} {$this show_state 89} {$this trigger_select_effects})
      (kAction_Cancel {rb4pc_hud_move 4 {$this get_ui_list}} {$this show_state 89} {$this trigger_select_effects})})))";
// The highway's row, whose words change, is the one that is none of the others; so are the notes' colors in theirs.
constexpr const char* kTrackPage = R"(
(91
  (view {$this get_auto_list_view})
  (enter
    {$this setup_confirm_actions 'Track'
      ({rb4pc_option 9} {rb4pc_option 10} {rb4pc_option 11} {rb4pc_option 12} {rb4pc_option 16} 'Note Colors'
       {rb4pc_highway} overshell_return)})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (('Hit Effects: On' 'Hit Effects: Off') {rb4pc_option 9 {$this get_ui_list} 0})
      (('Track Shine: On' 'Track Shine: Off') {rb4pc_option 10 {$this get_ui_list} 1})
      (('Full Combo Marker: On' 'Full Combo Marker: Off') {rb4pc_option 11 {$this get_ui_list} 2})
      (('Solo Callouts: On' 'Solo Callouts: Off') {rb4pc_option 12 {$this get_ui_list} 3})
      (('Streak Pattern: On' 'Streak Pattern: Off') {rb4pc_option 16 {$this get_ui_list} 4})
      ('Note Colors' {$this show_state 92})
      (overshell_return {$this show_state 93})
      {rb4pc_highway 1 {$this get_ui_list} 6}}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 93} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kNoteColorsPage = R"(
(92
  (view {$this get_auto_list_view})
  (enter
    {$this setup_confirm_actions 'Note Colors'
      ({rb4pc_note_color 0} {rb4pc_note_color 1} {rb4pc_note_color 2} {rb4pc_note_color 3} {rb4pc_note_color 4}
       'Reset Colors' overshell_return)})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (overshell_return {$this show_state 91})
      {rb4pc_note_color $list_data {$this get_ui_list}}}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 91} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
// What a song looks like: the pages above and the stage's (start_menu.cpp, "The Stage page"), whose first three rows (and the venue's frame rate, on the first page) are
// each changed in the state 95, as the song's speed in 85.
constexpr const char* kVisualsPage = R"(
(93
  (view {$this get_auto_list_view})
  (enter {$this setup_confirm_actions 'Visuals' (HUD Track Stage {rb4pc_menu_logo} {rb4pc_lyrics_color} overshell_return)})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (HUD {$this show_state 88})
      (Track {$this show_state 91})
      (Stage {$this show_state 94})
      (('Lyrics Color: Orange' 'Lyrics Color: Yellow' 'Lyrics Color: Green' 'Lyrics Color: Cyan' 'Lyrics Color: Blue'
        'Lyrics Color: Purple' 'Lyrics Color: Pink' 'Lyrics Color: Red') {rb4pc_lyrics_color 1 {$this get_ui_list} 4})
      (overshell_return {$this show_state 84})
      {rb4pc_menu_logo 1 {$this get_ui_list} 3}}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 84} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kStagePage = R"(
(94
  (view {$this get_auto_list_view})
  (enter
    {if {rb4pc_stage_new}
      {$this setup_confirm_actions 'Stage'
        ({rb4pc_stage 0} {rb4pc_stage 2} {rb4pc_stage 3} {rb4pc_option 15} {rb4pc_performance}
         overshell_return)}})
  (SELECT_MSG
    {local $list_data {($objId UIListCom) get_data_in_column token}}
    {switch $list_data
      (('Black Background: On' 'Black Background: Off') {rb4pc_option 15 {$this get_ui_list} 3})
      (('Performance Mode: On' 'Performance Mode: Off') {rb4pc_performance 1 {$this get_ui_list} 4})
      (overshell_return {$this show_state 93})
      {if {rb4pc_stage_open $list_data {$this get_ui_list}} {$this show_state 95}}}
    {$this trigger_select_effects})
  (on_cancel {$this show_state 93} {$this trigger_cancel_effects})
  (on_start ($user) {$this leave_options} {$this trigger_start_effects})))";
constexpr const char* kStageChoicePage = R"(
(95
  (view {$this get_auto_list_view})
  (allows_uilist_scrolling FALSE)
  (allows_uilist_selection FALSE)
  (UI_BUTTON_DOWN_MSG
    {switch $action
      (kAction_Left {rb4pc_stage_move -1 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Up {rb4pc_stage_move -1 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Right {rb4pc_stage_move 1 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Down {rb4pc_stage_move 1 {$this get_ui_list}} {$this trigger_widget_scroll_effects})
      (kAction_Confirm {$this show_state {rb4pc_stage_move 0 {$this get_ui_list}}} {$this trigger_select_effects})
      (kAction_Cancel {$this show_state {rb4pc_stage_move 0 {$this get_ui_list}}} {$this trigger_select_effects})})))";
// The way to it from the Start menu's list and a paused song's: the row asked for before the game makes its list, and
// what it opens.
constexpr const char* kStartMenuRow = "{rb4pc_menu_row}";
constexpr const char* kStartMenuCase = "('RB4PC Settings' {$this show_state 84} {$this trigger_select_effects})";
constexpr const char* kSongMenuCase = "('RB4PC Settings' {$this show_state 84})";  // this one has the effects for all

// Adds them to the Start menu's script (slot_states.dta). Everything of the game's stays.
bool AddStartMenuPage(Bytes& file) {
  Reader r(file, false);
  if (r.U8() != 1) return false;
  Script root;
  ReadScriptArray(r, root);
  if (r.o != file.size()) return false;
  Script* options = root.Find("kState_Options");
  Script* enter = options ? options->Find("enter") : nullptr;
  Script* select = options ? options->Find("SELECT_MSG") : nullptr;
  Script* branch = select ? select->Find("if_else") : nullptr;
  Script* choices = branch ? branch->Find("switch") : nullptr;
  Script* song = root.Find("kState_InSongMenu");
  Script* song_enter = song ? song->Find("enter") : nullptr;
  Script* song_select = song ? song->Find("SELECT_MSG") : nullptr;
  Script* song_branch = song_select ? song_select->Find("if_else") : nullptr;
  Script* song_do = song_branch ? song_branch->Find("do") : nullptr;
  Script* song_choices = song_do ? song_do->Find("switch") : nullptr;
  if (!enter || !choices || !choices->Find("instrument_options")) return false;
  if (!song_enter || !song_choices || !song_choices->Find("instrument_options")) return false;
  for (Script* first : {enter, song_enter}) {
    const char* row = kStartMenuRow;
    first->nodes.insert(first->nodes.begin() + 1, ParseScript(row)[0]);
  }
  const char* choice = kStartMenuCase;
  const char* song_choice = kSongMenuCase;
  choices->nodes.push_back(ParseScript(choice)[0]);
  song_choices->nodes.push_back(ParseScript(song_choice)[0]);
  for (const char* page : {kStartMenuPage, kSongSpeedPage, kGameplayPage, kMoreGameplayPage, kSoundPage, kHudPage, kHudPiecePage, kHudMovePage,
                           kTrackPage, kNoteColorsPage, kVisualsPage, kStagePage, kStageChoicePage})
    root.nodes.push_back(ParseScript(page)[0]);
  file.assign(1, 1);
  WriteScriptArray(file, root);
  return true;
}

// The song's title and artist (shown when a song starts, faded out 3 seconds later) stay for the whole song. Of the two
// texts' fade out, from 1 at its first frame to 0 at its 30th, the end is 1; and the state it plays in, which goes over
// to the next in 4 seconds and from there to the one that hides them, takes longer than any song. All of it or, should
// anything not be as expected, nothing.
bool KeepSongTitle(Bytes& entity) {
  const std::string text(entity.begin(), entity.end());
  const auto words = [](std::initializer_list<uint32_t> list) {
    std::string s;
    for (uint32_t v : list) for (int i = 0; i < 4; ++i) s.push_back(char(v >> (8 * i)));
    return s;
  };
  constexpr uint32_t kOne = 0x3F800000, kFrame30 = 0x41F00000, kFour = 0x40800000, kMillion = 0x49742400;
  const auto find_all = [&](const std::string& what, size_t from, size_t to) {
    std::vector<size_t> found;
    for (size_t at = text.find(what, from); at < to; at = text.find(what, at + 1)) found.push_back(at);
    return found;
  };
  const std::string name = "animate_out.propanim";
  const size_t anim = text.find("PropAnimResource" + words({uint32_t(name.size())}) + name);
  const size_t end = anim == std::string::npos ? anim : text.find("StateGraphResource", anim);
  const size_t states = text.find("text_animation.state");
  const size_t states_end = states == std::string::npos ? states : text.find("WaveformResource", states);
  if (end == std::string::npos || states_end == std::string::npos) return false;
  // Two keys, each its frame, value, two tangents and kind.
  const auto keys = find_all(words({2, 0, kOne, 0, 0, 1, kFrame30, 0, 0, 0, 1}), anim, end);
  const auto times = find_all(words({kFour}), states, states_end);  // the time, and what it is without a driver
  if (keys.size() != 2 || times.size() != 2 || times[1] - times[0] != 28) return false;
  const auto put = [&](size_t at, uint32_t value) {
    const std::string bytes = words({value});
    std::copy(bytes.begin(), bytes.end(), entity.begin() + ptrdiff_t(at));
  };
  for (const size_t at : keys) put(at + 7 * 4, kOne);
  for (const size_t at : times) put(at, kMillion);
  return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The buttons' pictures. The game has the PS4's (ps_*) and the Xbox One's (xo_*), and RB4.exe tells it which to show
// (lib_pad.cpp, ShowButtonsOf). Those without letters, a Steam Deck's and a Switch's are made here from the player's own
// files.

struct Picture {
  Bytes raw;
  size_t data = 0;  // where its one mip's pixels are
  bool blocks = false;  // BC3, else 32 bits a pixel
  Image img;
};

Picture ReadPicture(Bytes raw) {
  Picture p;
  Reader r(raw, false);
  r.o = 8 + 0x7c;
  if (r.U32() != 1) Fail("a button's picture is not one this reads");
  const int w = r.I32(), h = r.I32();
  r.Skip(12 + 4);
  const size_t size = r.U32();
  p.data = r.o;
  r.Skip(size);
  if (w <= 0 || h <= 0 || w > 1024 || h > 1024) Fail("a button's picture is not one this reads");
  const size_t pixels = size_t(w) * h;
  p.blocks = size == size_t((w + 3) / 4) * ((h + 3) / 4) * 16;
  if (p.blocks) {
    Bytes dds(128);
    std::memcpy(dds.data(), "DDS ", 4);
    SetU32(dds, 12, uint32_t(h));
    SetU32(dds, 16, uint32_t(w));
    SetU32(dds, 80, 4);
    SetU32(dds, 84, 0x35545844);  // DXT5
    dds.insert(dds.end(), raw.begin() + p.data, raw.begin() + p.data + size);
    p.img = DecodeDds(dds.data(), dds.size());
  } else if (size == pixels * 4) {
    p.img.w = w;
    p.img.h = h;
    p.img.rgba.assign(raw.begin() + p.data, raw.begin() + p.data + size);
  } else {
    Fail("a button's picture is not one this reads");
  }
  p.raw = std::move(raw);
  return p;
}

Bytes WritePicture(Picture p) {
  const Bytes data = p.blocks ? EncodeBlocks(p.img, BlockFormat::kBc3) : Bytes(p.img.rgba.begin(), p.img.rgba.end());
  std::copy(data.begin(), data.end(), p.raw.begin() + p.data);
  return std::move(p.raw);
}

int Light(const uint8_t* c) { return c[0] + c[1] + c[2]; }

// The dark inside of a button (its ring left out), centred in the picture; each is about 32 pixels wide.
constexpr int kInside = 11;
template <typename F>
void Inside(const Image& img, F&& each) {
  for (int y = img.h / 2 - kInside; y < img.h / 2 + kInside; ++y)
    for (int x = img.w / 2 - kInside; x < img.w / 2 + kInside; ++x)
      if (std::hypot(x + 0.5 - img.w / 2, y + 0.5 - img.h / 2) < kInside) each(size_t(y * img.w + x) * 4);
}

// The darkest and the lightest colour inside: the button's and its letter's.
std::pair<const uint8_t*, const uint8_t*> Colours(const Image& img) {
  const uint8_t *dark = nullptr, *light = nullptr;
  Inside(img, [&](size_t at) {
    const uint8_t* c = &img.rgba[at];
    if (!dark || Light(c) < Light(dark)) dark = c;
    if (!light || Light(c) > Light(light)) light = c;
  });
  return {dark, light};
}

// `button` with the letter of `letter` in its own colour.
void SetLetter(Image& button, const Image& letter) {
  if (button.w != letter.w || button.h != letter.h) Fail("the buttons' pictures are not of one size");
  const auto [from_dark, from_light] = Colours(letter);
  const auto [dark, light] = Colours(button);
  const std::array<uint8_t, 3> d{dark[0], dark[1], dark[2]}, l{light[0], light[1], light[2]};
  const double base = Light(from_dark), range = std::max(1, Light(from_light) - Light(from_dark));
  Inside(button, [&](size_t at) {
    const double t = (Light(&letter.rgba[at]) - base) / range;
    for (int k = 0; k < 3; ++k) button.rgba[at + k] = uint8_t(d[k] + t * (l[k] - d[k]) + 0.5);
  });
}

// RB's to an R: its first letter, in the middle.
void KeepFirstLetter(Image& img) {
  const Image was = img;
  const auto [dark, light] = Colours(was);
  const int cut = (Light(dark) + Light(light)) / 2, cx = img.w / 2, cy = img.h / 2;
  int first = 0, last = 0, best = 1 << 30;
  for (int x = cx - kInside; x < cx + kInside; ++x) {
    int lit = 0, sum = 0;
    for (int y = cy - 8; y < cy + 8; ++y) {
      const int v = Light(&was.rgba[size_t(y * img.w + x) * 4]);
      lit += v > cut;
      sum += v;
    }
    if (lit && !first) first = x;
    // The gap between the letters: the darkest column about the middle.
    if (x >= cx - 3 && x < cx + 3 && sum < best) { best = sum; last = x; }
  }
  if (!first || last <= first) Fail("the RB button's picture is not as this knows it");
  const int shift = cx - (first + last) / 2;
  for (int y = cy - kInside; y < cy + kInside; ++y)
    for (int x = cx - kInside - 1; x < cx + kInside + 1; ++x) {
      const int from = x - shift;
      const uint8_t* c = from >= first - 1 && from < last ? &was.rgba[size_t(y * img.w + from) * 4] : dark;
      std::copy(c, c + 3, &img.rgba[size_t(y * img.w + x) * 4]);
    }
}

// The Menu button's three lines to a plus.
void LinesToPlus(Image& img) {
  const Image was = img;
  const uint8_t* plate = &was.rgba[size_t(was.h / 2 * was.w + was.w / 4) * 4];
  int x0 = was.w, x1 = 0, y0 = was.h, y1 = 0;
  const uint8_t* ink = plate;
  for (int y = was.h / 5; y < was.h * 4 / 5; ++y)
    for (int x = was.w / 4; x < was.w * 3 / 4; ++x) {
      const uint8_t* c = &was.rgba[size_t(y * was.w + x) * 4];
      if (Light(c) > Light(plate) / 2) continue;
      x0 = std::min(x0, x); x1 = std::max(x1, x + 1); y0 = std::min(y0, y); y1 = std::max(y1, y + 1);
      if (Light(c) < Light(ink)) ink = c;
    }
  if (x1 <= x0 || y1 <= y0) Fail("the Menu button's picture is not as this knows it");
  const double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0, arm = (y1 - y0) / 2.0 + 0.5, half = std::max(1.0, arm / 4);
  for (int y = y0 - 1; y <= y1; ++y)
    for (int x = x0 - 1; x <= x1; ++x) {
      const double dx = std::abs(x + 0.5 - cx), dy = std::abs(y + 0.5 - cy);
      const auto in = [](double d, double edge) { return std::clamp(edge - d + 0.5, 0.0, 1.0); };
      const double t = std::max(in(dx, arm) * in(dy, half), in(dx, half) * in(dy, arm));
      for (int k = 0; k < 3; ++k)
        img.rgba[size_t(y * img.w + x) * 4 + k] = uint8_t(plate[k] + t * (ink[k] - plate[k]) + 0.5);
    }
}

// A voting prompt's plate without its button: the middle filled with the plate's own column beside it.
void RemoveButton(Image& img) {
  constexpr int kHalf = 24;  // the button and the shadow around it
  const int cx = img.w / 2;
  if (cx <= kHalf + 2) Fail("a voting prompt's picture is not as this knows it");
  for (int y = 0; y < img.h; ++y) {
    const uint8_t* plate = &img.rgba[size_t(y * img.w + cx - kHalf - 1) * 4];
    for (int x = cx - kHalf; x < cx + kHalf; ++x) std::copy(plate, plate + 4, &img.rgba[size_t(y * img.w + x) * 4]);
  }
}

std::vector<std::pair<std::string, Bytes>> ButtonPictures(const ArkIndex& index, ButtonArt art) {
  std::vector<std::pair<std::string, Bytes>> out;
  if (art == ButtonArt::kGame) return out;
  const std::string bar = "ui/textures/help_bar/", voting = "ui/textures/voting/", practice = "ui/practice/practice_";
  const struct { std::string before, after; } kinds[] = {{bar, "_combo_prompt_new_ui.bmp_ps4"},
                                                         {bar, "_vocals_prompt_new_ui.bmp_ps4"},
                                                         {voting, "_prompt_ui.png_ps4"}};
  if (art == ButtonArt::kColours) {
    // The game has them, for its guitars; for a controller and in the votes too.
    for (const std::string colour : {"green", "red", "yellow", "blue", "orange"}) {
      const Bytes plain = index.Load(bar + colour + "_prompt_new_ui.bmp_ps4");
      Picture vote = ReadPicture(index.Load(voting + "ps_" + colour + "_prompt_ui.png_ps4"));
      RemoveButton(vote.img);
      const Bytes plain_vote = WritePicture(std::move(vote));
      for (const std::string maker : {"ps_", "xo_"}) {
        for (const auto& kind : kinds)
          out.emplace_back(kind.before + maker + colour + kind.after, kind.before == voting ? plain_vote : plain);
      }
    }
    return out;
  }
  // The left shoulder buttons, in practice only: L1 and L2 for both.
  out.emplace_back(practice + "left_bump_ui.bmp_ps4", index.Load(practice + "left_1_ui.bmp_ps4"));
  out.emplace_back(practice + "left_trigger_ui.bmp_ps4", index.Load(practice + "left_2_ui.bmp_ps4"));
  for (const auto& kind : kinds) {
    const auto path = [&](const char* colour) { return kind.before + colour + kind.after; };
    if (art == ButtonArt::kSteamDeck) {
      out.emplace_back(path("xo_orange"), index.Load(path("ps_orange")));  // R1
      continue;
    }
    // A Switch's letters by place: B at the bottom (green), A right, Y left, X at the top.
    for (const auto& [to, from] : {std::pair{"xo_green", "xo_red"}, {"xo_red", "xo_green"}, {"xo_blue", "xo_yellow"},
                                   {"xo_yellow", "xo_blue"}}) {
      Picture button = ReadPicture(index.Load(path(to)));
      SetLetter(button.img, ReadPicture(index.Load(path(from))).img);
      out.emplace_back(path(to), WritePicture(std::move(button)));
    }
    Picture r = ReadPicture(index.Load(path("xo_orange")));
    KeepFirstLetter(r.img);
    out.emplace_back(path("xo_orange"), WritePicture(std::move(r)));
  }
  if (art == ButtonArt::kSwitch) {
    for (const std::string& path : {bar + "hamburger_prompt_new_ui.bmp_ps4", practice + "hamburger_ui.bmp_ps4",
                                    std::string("ui/game/textures/hamburger_prompt_new_small_ui.bmp_ps4")}) {
      Picture menu = ReadPicture(index.Load(path));
      LinesToPlus(menu.img);
      out.emplace_back(path, WritePicture(std::move(menu)));
    }
  }
  return out;
}

// The game's screens, fixed for a PC. `song_title`: KeepSongTitle too. `buttons`: ButtonPictures.
std::vector<std::pair<std::string, Bytes>> ScreenFixes(const ArkIndex& index, bool song_title, ButtonArt buttons) {
  std::vector<std::pair<std::string, Bytes>> out;
  const std::string menu = "ui/main_menu/main_menu.scene_ps4";
  if (index.Has(menu)) {
    Bytes scene = index.Load(menu);
    const bool gradient = FoldMenuGradient(scene), store = HideMenuStore(scene);
    if (!gradient) Log("main menu: the gradient was not found, left as it is");
    if (!store) Log("main menu: Get More Songs was not found, left as it is");
    const bool settings = store && AddSettings(index, scene, out);
    if (!settings) Log("main menu: RB4PC Settings was not added");
    if (!store || !AddQuitItem(scene)) Log("main menu: Quit Game was not added");
    if (gradient || store) out.emplace_back(menu, std::move(scene));
  }
  const std::string start = "ui/overshell/slot_states/slot_states.dta_dta_ps4";
  if (index.Has(start)) {
    Bytes script = index.Load(start);
    bool added = false;
    try {
      added = AddStartMenuPage(script);
    } catch (const std::exception& e) {
      Log("start menu: %s", e.what());
    }
    if (added) out.emplace_back(start, std::move(script));
    else Log("start menu: not as this knows it, left without our page");
  }
  const std::string title = "ui/game/song_artist_overlay.entity_ps4";
  if (song_title && index.Has(title)) {
    Bytes entity = index.Load(title);
    if (KeepSongTitle(entity)) out.emplace_back(title, std::move(entity));
    else Log("song title: not as this knows it, it fades out as always");
  }
  try {
    for (auto& file : ButtonPictures(index, buttons)) out.push_back(std::move(file));
  } catch (const std::exception& e) {
    Log("buttons: %s: the game's own stay", e.what());
  }
  return out;
}

ArkIndex ReadGameIndex(const fs::path& game_data) {
  ArkIndex index;
  const fs::path hdr = game_data / "main_ps4.hdr";
  std::error_code ec;
  if (!fs::exists(hdr, ec)) Fail("the game's main_ps4.hdr is missing (install the game first)");
  index.Read(hdr);
  return index;
}

// ---------------------------------------------------------------------------------------------------------------
// The Characters folder

constexpr const char* kStateFile = "rb4_character.txt";

void ReadState(const fs::path& folder, Character& c) {
  std::ifstream f(folder / kStateFile, std::ios::binary);
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
    if (key == "on") c.on = value == "1";
    else if (key == "gender") c.male = value == "male";
    else if (key == "costume") c.costume = value;
  }
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// The interface

// What the built files hold beyond the characters (ScreenFixes): a new one rebuilds them once.
constexpr const char* kStampFile = "rb4_mods.txt";
constexpr const char* kFilesVersion = "screen fixes 17";
std::string FilesStamp(bool song_title, ButtonArt buttons) {
  return std::string(kFilesVersion) + (song_title ? ", song title" : "") +
         (buttons == ButtonArt::kColours ? ", buttons without letters" : buttons == ButtonArt::kSteamDeck ? ", Steam Deck buttons" : buttons == ButtonArt::kSwitch ? ", Switch buttons" : "");
}

Library ScanFolder(const fs::path& folder) {
  Library lib;
  lib.folder = folder;
  std::error_code ec;
  for (auto it = fs::directory_iterator(folder, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    if (!it->is_directory(ec)) continue;
    const std::string name = Utf8(it->path().filename());
    if (name.empty() || name[0] == '.') continue;
    Character c;
    c.folder = name;
    c.name = name;
    try {
      const ModFiles m = FindModFiles(it->path());
      const Ini ini = ReadIni(m.ini);
      if (!ini.Get("characterinfo.name").empty()) c.name = ini.Get("characterinfo.name");
      else if (!ini.Get("modinfo.name").empty()) c.name = ini.Get("modinfo.name");
      c.author = ini.Get("modinfo.author");
      c.male = Lower(ini.Get("characterinfo.gender")) != "female";
    } catch (const std::exception& e) {
      c.error = e.what();
    }
    ReadState(it->path(), c);
    lib.characters.push_back(std::move(c));
  }
  std::sort(lib.characters.begin(), lib.characters.end(),
            [](const Character& a, const Character& b) { return Lower(a.folder) < Lower(b.folder); });
  return lib;
}

bool Save(const Library& library, const Character& c) {
  const std::string text = std::string("on=") + (c.on ? "1" : "0") + "\ngender=" + (c.male ? "male" : "female") +
                           "\ncostume=" + c.costume + "\n";
  return WriteFileAtomically(library.folder / FromUtf8(c.folder) / kStateFile, Bytes(text.begin(), text.end()));
}

AddResult AddFrom(const fs::path& characters_folder, Library& library, const fs::path& source) {
  AddResult r;
  try {
    const ModFiles m = FindModFiles(source);
    const fs::path root = m.ini.parent_path();
    std::string folder = Utf8(root.filename());
    for (char& ch : folder) if (ch == '.' && &ch == &folder[0]) ch = '_';
    if (folder.empty()) folder = "Character";
    std::error_code ec;
    fs::create_directories(characters_folder, ec);
    std::string unique = folder;
    for (int n = 2; fs::exists(characters_folder / FromUtf8(unique), ec); ++n) unique = folder + " " + std::to_string(n);
    const fs::path dest = characters_folder / FromUtf8(unique);
    fs::path staging = characters_folder / FromUtf8(".adding " + unique);
    fs::remove_all(staging, ec);
    fs::create_directories(staging, ec);
    if (ec) Fail("cannot write the Characters folder: " + ec.message());
    std::vector<fs::path> copy = m.skins;
    copy.push_back(m.ini);
    copy.push_back(m.skeleton);
    for (const fs::path& skin : m.skins) {
      std::string t = Utf8(skin.filename());
      t = t.substr(0, t.size() - std::string(".skin.xen").size()) + ".tex.xen";
      const fs::path tex = FindFile(source, t);
      if (!tex.empty()) copy.push_back(tex);
    }
    for (const fs::path& f : copy) {
      fs::copy_file(f, staging / f.filename(), fs::copy_options::overwrite_existing, ec);
      if (ec) { fs::remove_all(staging, ec); Fail("cannot copy " + Utf8(f.filename()) + ": " + ec.message()); }
    }
    fs::rename(staging, dest, ec);
    if (ec) { fs::remove_all(staging, ec); Fail("cannot write the Characters folder: " + ec.message()); }
    Library fresh = ScanFolder(characters_folder);
    for (Character& c : fresh.characters) {
      if (c.folder != unique) continue;
      c.on = true;
      Save(fresh, c);
    }
    library = std::move(fresh);
    r.ok = true;
    r.folder = unique;
  } catch (const std::exception& e) {
    r.error = e.what();
  }
  return r;
}

bool Remove(Library& library, size_t index) {
  if (index >= library.characters.size()) return false;
  std::error_code ec;
  const fs::path dir = library.folder / FromUtf8(library.characters[index].folder);
  const fs::path gone = library.folder / FromUtf8(".removing " + library.characters[index].folder);
  fs::rename(dir, gone, ec);
  if (ec) return false;
  fs::remove_all(gone, ec);
  library.characters.erase(library.characters.begin() + ptrdiff_t(index));
  return true;
}

std::string CostumeDisplayName(const std::string& costume) {
  std::string s = costume;
  for (const char* prefix : {"costume_", "bodysuits_", "bodysuit_"})
    if (s.rfind(prefix, 0) == 0) { s = s.substr(std::strlen(prefix)); break; }
  bool up = true;
  for (char& c : s) {
    if (c == '_') { c = ' '; up = true; continue; }
    if (up) c = char(std::toupper(static_cast<unsigned char>(c)));
    up = false;
  }
  return s;
}

bool AssignCostumesIn(const fs::path& game_data, Library& library, std::string* error) {
  try {
    const ArkIndex index = ReadGameIndex(game_data);
    std::set<std::string> taken_files;
    std::set<std::pair<bool, std::string>> taken;
    std::vector<Character*> need;
    // Characters on keep their costume while it is still theirs alone.
    for (Character& c : library.characters) {
      if (!c.on) continue;
      if (!c.costume.empty() && !taken.count({c.male, c.costume})) {
        if (auto plan = PlanCostume(index, c.male, c.costume)) {
          const std::set<std::string> f = plan->Files();
          if (std::none_of(f.begin(), f.end(), [&](const std::string& s) { return taken_files.count(s) > 0; })) {
            taken.insert({c.male, c.costume});
            taken_files.insert(f.begin(), f.end());
            continue;
          }
        }
      }
      need.push_back(&c);
    }
    for (Character* c : need) {
      const std::string before = c->costume;
      c->costume.clear();
      const auto& list = c->male ? std::vector<const char*>(std::begin(kMaleCostumes), std::end(kMaleCostumes))
                                 : std::vector<const char*>(std::begin(kFemaleCostumes), std::end(kFemaleCostumes));
      for (const char* costume : list) {
        if (taken.count({c->male, costume})) continue;
        auto plan = PlanCostume(index, c->male, costume);
        if (!plan) continue;
        const std::set<std::string> f = plan->Files();
        if (std::any_of(f.begin(), f.end(), [&](const std::string& s) { return taken_files.count(s) > 0; })) continue;
        c->costume = costume;
        taken.insert({c->male, costume});
        taken_files.insert(f.begin(), f.end());
        break;
      }
      if (c->costume.empty()) c->error = "no free costume left for another " + std::string(c->male ? "male" : "female") + " character";
      if (c->costume != before) Save(library, *c);
    }
    return true;
  } catch (const std::exception& e) {
    if (error) *error = e.what();
    return false;
  }
}

ButtonArt BuiltButtons(const fs::path& out_folder) {
  for (const ButtonArt buttons : {ButtonArt::kColours, ButtonArt::kSteamDeck, ButtonArt::kSwitch})
    if (FilesCurrent(out_folder, false, buttons) || FilesCurrent(out_folder, true, buttons)) return buttons;
  return ButtonArt::kGame;
}

bool FilesCurrent(const fs::path& out_folder, bool song_title, ButtonArt buttons) {
  Bytes stamp;
  return ReadFile(out_folder / kStampFile, stamp) && std::string(stamp.begin(), stamp.end()) == FilesStamp(song_title, buttons);
}

std::string BuildFiles(const fs::path& game_data, const fs::path& characters_folder,
                       const std::vector<Character>& characters, const fs::path& out_folder,
                       const std::function<void(size_t, const std::string&)>& progress,
                       std::vector<std::pair<std::string, std::string>>& errors, bool song_title, ButtonArt buttons) {
  std::error_code ec;
  const fs::path hdr_out = out_folder / "main_ps4.hdr", ark_out = out_folder / "mods_ps4_0.ark";
  try {
    std::vector<const Character*> on;
    for (const Character& c : characters) if (c.on && !c.costume.empty()) on.push_back(&c);
    const ArkIndex index = ReadGameIndex(game_data);
    std::vector<std::pair<std::string, Bytes>> files;
    std::set<std::string> written;
    bool any_male = false, any_female = false;
    size_t built = 0;
    for (size_t i = 0; i < on.size(); ++i) {
      const Character& c = *on[i];
      if (progress) progress(i, c.name);
      try {
        auto plan = PlanCostume(index, c.male, c.costume);
        if (!plan) Fail("its costume " + c.costume + " is not in the game");
        std::vector<std::pair<std::string, Bytes>> mine;
        BuildCharacter(index, characters_folder / FromUtf8(c.folder), c.male, *plan, mine);
        bool clash = false;
        for (const auto& f : mine) clash |= written.count(f.first) > 0;
        if (clash) Fail("its costume shares files with another character's");
        for (auto& f : mine) { written.insert(f.first); files.push_back(std::move(f)); }
        (c.male ? any_male : any_female) = true;
        errors.emplace_back(c.folder, std::string());
        ++built;
        Log("characters: %s built into %s (%s)", c.name.c_str(), c.costume.c_str(), c.male ? "male" : "female");
      } catch (const std::exception& e) {
        errors.emplace_back(c.folder, e.what());
        Log("characters: %s not built: %s", c.name.c_str(), e.what());
      }
    }
    // The head and hair custom characters wear: hidden.
    for (int g = 0; g < 2; ++g) {
      if (!(g ? any_male : any_female)) continue;
      for (const char* outfit_path : g ? kMaleHidden : kFemaleHidden) {
        if (!index.Has(outfit_path)) continue;
        for (const std::string& mesh : ReadOutfit(index.Load(outfit_path)).AllMeshes())
          if (index.Has(mesh) && written.insert(mesh).second) files.emplace_back(mesh, HiddenMesh(index.Load(mesh)));
      }
    }
    // The game's own screens, fixed for every player (characters or not).
    for (auto& f : ScreenFixes(index, song_title, buttons)) { written.insert(f.first); files.push_back(std::move(f)); }
    if (files.empty()) {
      fs::remove(hdr_out, ec);
      fs::remove(ark_out, ec);
      return {};
    }
    Bytes ark;
    const Bytes hdr = index.Rewritten(files, "mods_ps4_0.ark", ark);
    fs::create_directories(out_folder, ec);
    if (!WriteFileAtomically(ark_out, ark) || !WriteFileAtomically(hdr_out, hdr))
      Fail("cannot write " + Utf8(out_folder) + " (is the game running?)");
    const std::string stamp = FilesStamp(song_title, buttons);
    WriteFileAtomically(out_folder / kStampFile, Bytes(stamp.begin(), stamp.end()));
    return {};
  } catch (const std::exception& e) {
    return e.what();
  }
}

#ifndef CHARACTER_MODS_TOOL
void Build::Run(fs::path exe_dir, Library library) {
  std::vector<std::pair<std::string, std::string>> errors;
  size_t count = 0;
  for (const Character& c : library.characters) count += c.on && !c.costume.empty();
  {
    std::lock_guard lock(mutex_);
    progress_.count = count;
  }
  const std::string error = BuildFiles(GameDataRoot(exe_dir), library.folder, library.characters, exe_dir / "mods",
                                       [&](size_t i, const std::string& name) {
                                         std::lock_guard lock(mutex_);
                                         progress_.index = i;
                                         progress_.current = name;
                                       },
                                       errors, library.song_title, library.buttons);
  std::lock_guard lock(mutex_);
  errors_ = errors;
  progress_.built = size_t(std::count_if(errors.begin(), errors.end(), [](const auto& e) { return e.second.empty(); }));
  progress_.error = error;
  progress_.state = error.empty() ? State::kDone : State::kFailed;
}

fs::path CharactersFolder(const fs::path& exe_dir) { return GameUserDataFolder(exe_dir) / "Characters"; }
Library Scan(const fs::path& exe_dir) { return ScanFolder(CharactersFolder(exe_dir)); }
AddResult Add(const fs::path& exe_dir, Library& library, const fs::path& source) {
  return AddFrom(CharactersFolder(exe_dir), library, source);
}
bool AssignCostumes(const fs::path& exe_dir, Library& library, std::string* error) {
  return AssignCostumesIn(GameDataRoot(exe_dir), library, error);
}

Build::~Build() {
  if (thread_.joinable()) thread_.join();
}

void Build::Start(const fs::path& exe_dir, const Library& library) {
  if (thread_.joinable()) thread_.join();
  {
    std::lock_guard lock(mutex_);
    progress_ = {};
    progress_.state = State::kRunning;
    errors_.clear();
  }
  thread_ = std::thread([this, exe_dir, library] { Run(exe_dir, library); });
}

Build::Progress Build::Get() const {
  std::lock_guard lock(mutex_);
  return progress_;
}

std::vector<std::pair<std::string, std::string>> Build::Errors() const {
  std::lock_guard lock(mutex_);
  return errors_;
}
#endif

}  // namespace launcher::characters
