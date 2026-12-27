
#include "Renderer.hpp"
#include <algorithm>
#include <cstddef>
#include <pcg/pcg_random.hpp>

CPURenderer::CPURenderer(size_t imageWidth, size_t imageHeight,
                         HittableList &world, Camera &cam,
                         Buffer<Pixel> &imageBuffer, size_t spp)
    : imageWidth_(imageWidth), imageHeight_(imageHeight), world_(world),
      cam_(cam), imageBuffer_(imageBuffer), pcg32Buffer(imageBuffer.getSize()),
      accum_(imageBuffer.getSize()), spp_(spp) {

  for (auto &acc : accum_.getData())
    acc = Vec3{0.0};
  splitIntoTiles(64, 64);
  // Each pixel owns a PCG stream so tiles can run in parallel; streams advance
  // across render() calls, making successive frames independent samples.
  std::random_device rd;
  pcg32 master(rd());
  for (auto &pcg : pcg32Buffer.getData()) {
    pcg.seed(master());
  }
}
void CPURenderer::splitIntoTiles(size_t tileWidth, size_t tileHeight) {
  tiles_.clear();
  for (size_t y = 0; y < imageHeight_; y += tileHeight) {
    for (size_t x = 0; x < imageWidth_; x += tileWidth) {
      size_t w = std::min(tileWidth, imageWidth_ - x);
      size_t h = std::min(tileHeight, imageHeight_ - y);
      tiles_.emplace_back(x, y, w, h);
    }
  }
}

void CPURenderer::renderTiles(Tile &tile, Camera &cam, HittableList &world_) {
  for (size_t y = tile.fromY_; y < tile.fromY_ + tile.height_; ++y) {
    for (size_t x = tile.fromX_; x < tile.fromX_ + tile.width_; ++x) {
      Vec3 col{0.0, 0.0, 0.0};
      for (size_t s = 0; s < spp_; ++s) {
        auto &seed = pcg32Buffer[y * imageWidth_ + x];
        // Sub-pixel jitter: jittered primary rays anti-alias edges and filter
        // high-frequency patterns such as the checkerboard.
        Ray r = cam.getRay(static_cast<double>(x) + randomDouble(seed, 0, 1),
                           static_cast<double>(y) + randomDouble(seed, 0, 1));
        col += rayColor(0, seed, r, Vec3{1.0, 1.0, 1.0});
        seed.discard(1);
      }
      auto idx = y * imageWidth_ + x;
      // Add this call's samples to the float accumulator and emit the running
      // mean.
      accum_[idx] += col;
      Vec3 avg = accum_[idx] / static_cast<double>(samplesDone_);
      imageBuffer_[idx] = Pixel{toByte(avg.x), toByte(avg.y), toByte(avg.z)};
    }
  }
}

Vec3 CPURenderer::rayColor(size_t depth, pcg32 &rng, Ray r, Vec3 attenuation) {

  if (depth >= cam_.maxDepth_)
    return {0, 0, 0};
  depth++;

  Ray scattered;
  HitInfo hitInf{};
  bool hit = world_.hit(r, 0.0001, std::numeric_limits<double>::max(), hitInf);
  if (hit) {
    if (hitInf.mat->scatter(rng, r, hitInf, attenuation, scattered))
      return attenuation * rayColor(depth, rng, scattered, attenuation);
    return {0, 0, 0};
  } else {
    auto a = 0.5 * (normalize(r.dir_).y + 1);
    Vec3 down{0.5, 0.7, 1.0};
    Vec3 up{1, 1, 1.0};
    return a * down + (1 - a) * up;
  }
}
bool CPURenderer::render() {
  // Advance the sample count before the parallel loop so renderTiles() divides
  // the accumulator by the inclusive total.
  samplesDone_ += spp_;
  tbb::parallel_for(size_t(0), tiles_.size(),
                    [this](size_t i) { renderTiles(tiles_[i], cam_, world_); });
  return true;
}
