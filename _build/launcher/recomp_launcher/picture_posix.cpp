// Pictures from files for the profiles (picture.h), on Linux: stb_image reads them (PNG, JPEG, BMP, GIF's first
// frame), a box filter scales them, and PNGs are written with stored deflate blocks (larger than Windows' WIC writes,
// a 256x256 photo about 256 KB, read the same by any decoder). picture.cpp is the Windows build's, through WIC.

#ifndef _WIN32

#include "picture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "posix.h"

namespace launcher {
namespace {

std::optional<Rgba> FromMemory(const uint8_t* data, size_t size, int max_side) {
  if (!data || !size) return std::nullopt;
  int width = 0, height = 0, channels = 0;
  stbi_uc* pixels = stbi_load_from_memory(data, int(size), &width, &height, &channels, 4);
  if (!pixels) return std::nullopt;
  std::optional<Rgba> result;
  if (width > 0 && height > 0 && (max_side <= 0 || (width <= max_side && height <= max_side))) {
    Rgba picture;
    picture.width = width;
    picture.height = height;
    picture.pixels.assign(pixels, pixels + size_t(width) * size_t(height) * 4);
    result = std::move(picture);
  }
  stbi_image_free(pixels);
  return result;
}

std::optional<Rgba> FromFile(const std::filesystem::path& path, int max_side) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::nullopt;
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  return FromMemory(data.data(), data.size(), max_side);
}

// The part (x, y, w, h) of `source` scaled to width x height: each pixel the average of the source's area under it
// (bilinear when enlarging), with premultiplied alpha so that transparent pixels add no color.
Rgba Scale(const Rgba& source, double x0, double y0, double w, double h, int width, int height) {
  Rgba out;
  out.width = width;
  out.height = height;
  out.pixels.resize(size_t(width) * size_t(height) * 4);
  const double sx = w / width, sy = h / height;
  auto at = [&](int x, int y) {
    x = std::clamp(x, 0, source.width - 1);
    y = std::clamp(y, 0, source.height - 1);
    return &source.pixels[(size_t(y) * size_t(source.width) + size_t(x)) * 4];
  };
  for (int oy = 0; oy < height; ++oy) {
    for (int ox = 0; ox < width; ++ox) {
      double sum[4] = {0, 0, 0, 0};
      double weight = 0;
      if (sx <= 1.0 && sy <= 1.0) {
        // Enlarging: bilinear between the four nearest.
        double fx = x0 + (ox + 0.5) * sx - 0.5, fy = y0 + (oy + 0.5) * sy - 0.5;
        int ix = int(std::floor(fx)), iy = int(std::floor(fy));
        double ax = fx - ix, ay = fy - iy;
        for (int k = 0; k < 4; ++k) {
          int dx = k & 1, dy = k >> 1;
          double wk = (dx ? ax : 1 - ax) * (dy ? ay : 1 - ay);
          const uint8_t* p = at(ix + dx, iy + dy);
          double a = p[3] / 255.0;
          sum[0] += p[0] * a * wk;
          sum[1] += p[1] * a * wk;
          sum[2] += p[2] * a * wk;
          sum[3] += p[3] * wk;
          weight += wk;
        }
      } else {
        double left = x0 + ox * sx, right = left + sx, top = y0 + oy * sy, bottom = top + sy;
        for (int y = int(std::floor(top)); y < int(std::ceil(bottom)); ++y) {
          double wy = std::min<double>(bottom, y + 1) - std::max<double>(top, y);
          for (int x = int(std::floor(left)); x < int(std::ceil(right)); ++x) {
            double wx = std::min<double>(right, x + 1) - std::max<double>(left, x);
            double wk = wx * wy;
            if (wk <= 0) continue;
            const uint8_t* p = at(x, y);
            double a = p[3] / 255.0;
            sum[0] += p[0] * a * wk;
            sum[1] += p[1] * a * wk;
            sum[2] += p[2] * a * wk;
            sum[3] += p[3] * wk;
            weight += wk;
          }
        }
      }
      uint8_t* o = &out.pixels[(size_t(oy) * size_t(width) + size_t(ox)) * 4];
      double alpha = weight > 0 ? sum[3] / weight : 0;
      for (int c = 0; c < 3; ++c) {
        double value = alpha > 0 ? sum[c] / weight / (alpha / 255.0) : 0;
        o[c] = uint8_t(std::clamp(value + 0.5, 0.0, 255.0));
      }
      o[3] = uint8_t(std::clamp(alpha + 0.5, 0.0, 255.0));
    }
  }
  return out;
}

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t crc = 0) {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void Be32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v >> 24));
  out.push_back(uint8_t(v >> 16));
  out.push_back(uint8_t(v >> 8));
  out.push_back(uint8_t(v));
}

void Chunk(std::vector<uint8_t>& png, const char type[4], const std::vector<uint8_t>& data) {
  Be32(png, uint32_t(data.size()));
  size_t start = png.size();
  png.insert(png.end(), type, type + 4);
  png.insert(png.end(), data.begin(), data.end());
  Be32(png, Crc32(&png[start], png.size() - start));
}

}  // namespace

std::optional<Rgba> DecodePicture(const std::vector<uint8_t>& file) { return FromMemory(file.data(), file.size(), 1024); }

std::optional<Rgba> LoadPicture(const std::filesystem::path& path) { return FromFile(path, 1024); }

std::optional<Rgba> LoadSquarePicture(const std::filesystem::path& path, int size) {
  std::optional<Rgba> picture = FromFile(path, 0);
  if (!picture || size <= 0) return std::nullopt;
  const int side = std::min(picture->width, picture->height);
  return Scale(*picture, (picture->width - side) / 2, (picture->height - side) / 2, side, side, size, size);
}

std::optional<Rgba> LoadStretchedPicture(const std::filesystem::path& path, int width, int height, int* file_width,
                                         int* file_height) {
  std::optional<Rgba> picture = FromFile(path, 0);
  if (!picture) return std::nullopt;
  if (file_width) *file_width = picture->width;
  if (file_height) *file_height = picture->height;
  if (width <= 0 || height <= 0) return std::nullopt;
  return Scale(*picture, 0, 0, picture->width, picture->height, width, height);
}

bool SavePng(const std::filesystem::path& path, const Rgba& picture) {
  if (picture.width <= 0 || picture.height <= 0 ||
      picture.pixels.size() < size_t(picture.width) * size_t(picture.height) * 4) {
    return false;
  }
  // The rows, each after its filter byte (0: none).
  std::vector<uint8_t> raw;
  const size_t row = size_t(picture.width) * 4;
  raw.reserve((row + 1) * size_t(picture.height));
  for (int y = 0; y < picture.height; ++y) {
    raw.push_back(0);
    raw.insert(raw.end(), picture.pixels.begin() + ptrdiff_t(row * size_t(y)),
               picture.pixels.begin() + ptrdiff_t(row * size_t(y + 1)));
  }
  // zlib: stored blocks of at most 65,535 bytes, then the Adler-32.
  std::vector<uint8_t> zlib = {0x78, 0x01};
  for (size_t at = 0; at < raw.size() || raw.empty();) {
    size_t length = std::min<size_t>(65535, raw.size() - at);
    bool last = at + length == raw.size();
    zlib.push_back(last ? 1 : 0);
    zlib.push_back(uint8_t(length));
    zlib.push_back(uint8_t(length >> 8));
    zlib.push_back(uint8_t(~length));
    zlib.push_back(uint8_t(~length >> 8));
    zlib.insert(zlib.end(), raw.begin() + ptrdiff_t(at), raw.begin() + ptrdiff_t(at + length));
    at += length;
    if (last) break;
  }
  uint32_t a = 1, b = 0;
  for (uint8_t byte : raw) {
    a = (a + byte) % 65521;
    b = (b + a) % 65521;
  }
  Be32(zlib, (b << 16) | a);

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> header;
  Be32(header, uint32_t(picture.width));
  Be32(header, uint32_t(picture.height));
  header.insert(header.end(), {8, 6, 0, 0, 0});  // 8 bits, RGBA, deflate, no filter method, no interlace
  Chunk(png, "IHDR", header);
  Chunk(png, "IDAT", zlib);
  Chunk(png, "IEND", {});

  std::filesystem::path temporary = path;
  temporary += ".tmp";
  {
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
    if (!file) return false;
  }
  return posix::Replace(temporary, path);
}

}  // namespace launcher

#endif  // _WIN32
