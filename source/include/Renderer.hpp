
#pragma once

#include "Buffer.hpp"
#include "Camera.hpp"
#include "Hittable.hpp"
#include "Ray.hpp"
#include "pcg/pcg_random.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <tbb/parallel_for.h>

static inline uint8_t toByte(double col) {
  return static_cast<uint8_t>(std::lround(std::clamp(col, 0.0, 1.0) * 255.0));
}

class CPURenderer {
public:
  struct Pixel final {
    uint8_t r;
    uint8_t g;
    uint8_t b;
  };

  struct Tile final {
    size_t fromX_, fromY_, width_, height_;
  };

  CPURenderer(size_t imageWidth, size_t imageHeight, HittableList &world,
              Camera &cam, Buffer<Pixel> &imageBuffer, size_t spp);

  bool render();

private:
  size_t imageWidth_;
  size_t imageHeight_;
  HittableList &world_;
  Camera &cam_;
  Buffer<Pixel> &imageBuffer_;
  Buffer<pcg32> pcg32Buffer;
  // Float sum of every sample per pixel across render() calls; the running mean
  // is written to the 8-bit image buffer.
  Buffer<Vec3> accum_;
  size_t spp_;
  // Total samples per pixel accumulated so far (advanced by spp_ per render()).
  size_t samplesDone_{0};
  std::vector<Tile> tiles_;

  void splitIntoTiles(size_t tileWidth, size_t tileHeight);
  void renderTiles(Tile &tile, Camera &cam, HittableList &world_);
  Vec3 rayColor(size_t depth, pcg32 &rng, Ray r, Vec3 attenuation);
};
