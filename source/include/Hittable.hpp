
#pragma once

#include "Random.hpp"
#include "Ray.hpp"
#include "Vector.hpp"
#include <cmath>
#include <limits>
#include <memory>
#include <vector>

class Material;
// Shared state for closest-hit tests; t is updated in place so each primitive
// only records hits closer than the current nearest one.
struct HitInfo {
  Vec3 p, n;
  double t{std::numeric_limits<double>::infinity()};
  bool frontFace;
  Material *mat;
};

class Sphere final {
public:
  Sphere(Vec3 center, double radius, std::shared_ptr<Material> mat)
      : center_(center), radius_(radius), mat_(mat) {}
  bool hit(Ray &r, double tMin, double tMax, HitInfo &hitInf) const {
    Vec3 oc = center_ - r.orig_;
    auto a = dot(r.dir_, r.dir_);
    auto h = dot(r.dir_, oc);
    auto c = dot(oc, oc) - radius_ * radius_;
    auto discriminant = h * h - a * c;

    if (discriminant < 0)
      return false;

    auto sqrtd = sqrt(discriminant);

    // Geometric form (h = dot(dir, oc)); try both roots since the sphere is
    // two-sided.
    auto root = (h - sqrtd) / a;
    if (root < tMin || root > tMax) {
      root = (h + sqrtd) / a;
      if (root < tMin || root > tMax)
        return false;
    }

    if (root < hitInf.t) {
      hitInf.t = root;
      hitInf.p = r.at(hitInf.t);
      hitInf.n = (hitInf.p - center_) / radius_;
      hitInf.frontFace = dot(r.dir_, hitInf.n) < 0;
      if (!hitInf.frontFace)
        hitInf.n = -hitInf.n;
      hitInf.mat = mat_.get();
    }
    return true;
  }

private:
  Vec3 center_;
  double radius_;
  std::shared_ptr<Material> mat_;
};

class Plane final {
public:
  Plane(Vec3 center, Vec3 normal, std::shared_ptr<Material> mat)
      : center_(center), normal_(normalize(normal)), mat_(mat) {}
  bool hit(Ray &r, double tMin, double tMax, HitInfo &hitInf) const {
    auto denom = dot(r.dir_, normal_);
    if (std::abs(denom) < 1e-12)
      return false;
    auto root = dot(center_ - r.orig_, normal_) / denom;
    if (root < tMin || root > tMax) {
      return false;
    }
    if (root < hitInf.t) {
      hitInf.t = root;
      hitInf.p = r.at(hitInf.t);
      hitInf.n = normal_;
      hitInf.frontFace = dot(r.dir_, hitInf.n) < 0;
      if (!hitInf.frontFace)
        hitInf.n = -hitInf.n;
      hitInf.mat = mat_.get();
    }
    return true;
  }

private:
  Vec3 center_;
  Vec3 normal_;
  std::shared_ptr<Material> mat_;
};

class Triangle final {
public:
  Triangle(Vec3 a, Vec3 b, Vec3 c, std::shared_ptr<Material> mat)
      : a_(a), b_(b), c_(c), n_(normalize(cross(b - a, c - a))), mat_(mat) {}
  // Moller-Trumbore intersection; two-sided, facing normal is flipped per hit.
  bool hit(Ray &r, double tMin, double tMax, HitInfo &hitInf) const {
    Vec3 e1 = b_ - a_;
    Vec3 e2 = c_ - a_;
    Vec3 pvec = cross(r.dir_, e2);
    auto det = dot(e1, pvec);
    if (std::abs(det) < 1e-12)
      return false;
    auto invDet = 1.0 / det;
    Vec3 tvec = r.orig_ - a_;
    auto u = dot(tvec, pvec) * invDet;
    if (u < 0 || u > 1)
      return false;
    Vec3 qvec = cross(tvec, e1);
    auto v = dot(r.dir_, qvec) * invDet;
    if (v < 0 || u + v > 1)
      return false;
    auto root = dot(e2, qvec) * invDet;
    if (root < tMin || root > tMax)
      return false;
    if (root < hitInf.t) {
      hitInf.t = root;
      hitInf.p = r.at(root);
      hitInf.n = n_;
      hitInf.frontFace = dot(r.dir_, hitInf.n) < 0;
      if (!hitInf.frontFace)
        hitInf.n = -hitInf.n;
      hitInf.mat = mat_.get();
    }
    return true;
  }

private:
  Vec3 a_, b_, c_, n_;
  std::shared_ptr<Material> mat_;
};

class HittableList {
public:
  HittableList() = default;
  void add(std::shared_ptr<Sphere> object) {
    spheres_.push_back(std::move(*object));
  }
  void add(std::shared_ptr<Plane> object) {
    planes_.push_back(std::move(*object));
  }
  void add(std::shared_ptr<Triangle> object) {
    triangles_.push_back(std::move(*object));
  }
  bool hit(Ray &r, double tMin, double tMax, HitInfo &hitInf) const {
    bool hitAnyThing{false};
    for (auto &obj : spheres_) {
      if (obj.hit(r, tMin, tMax, hitInf))
        hitAnyThing = true;
    }
    for (auto &obj : planes_) {
      if (obj.hit(r, tMin, tMax, hitInf))
        hitAnyThing = true;
    }
    for (auto &obj : triangles_) {
      if (obj.hit(r, tMin, tMax, hitInf))
        hitAnyThing = true;
    }
    return hitAnyThing;
  }

private:
  // Stored by concrete type so hit() can call non-virtual, inlinable methods.
  std::vector<Sphere> spheres_;
  std::vector<Plane> planes_;
  std::vector<Triangle> triangles_;
};

// Materials use an explicit kind tag instead of a virtual scatter() so the
// bounce loop avoids indirect calls.
class Material {
public:
  enum class Kind { Lambert, Metal, Dielectric, Solid, Checker };
  virtual ~Material() = default;
  bool scatter(pcg32 &rng, const Ray &r, const HitInfo &hitInf,
               Vec3 &attenuation, Ray &scattered) const;

protected:
  explicit Material(Kind kind) : kind_(kind) {}

private:
  Kind kind_;
};

class Metal final : public Material {
public:
  Metal() : Material(Kind::Metal) {}
  bool scatter(pcg32 &rng, const Ray &r, const HitInfo &hitInf,
               Vec3 &attenuation, Ray &scattered) const {
    attenuation = {1.0, 1.0, 1.0};
    Vec3 reflected = normalize(reflect(r.dir_, hitInf.n));
    scattered = {hitInf.p, reflected};
    return true;
  }
};

class Lambert final : public Material {
public:
  Lambert() : Material(Kind::Lambert) {}
  bool scatter(pcg32 &rng, const Ray &r, const HitInfo &hitInf,
               Vec3 &attenuation, Ray &scattered) const {
    attenuation = {0.75, 0.75, 0.75};
    scattered = {hitInf.p,
                 normalize(hitInf.n + Vec3(sphericalRand(rng)))};
    return true;
  }
};

class Solid final : public Material {
public:
  explicit Solid(Vec3 albedo)
      : Material(Kind::Solid), albedo_(albedo) {}
  bool scatter(pcg32 &rng, const Ray &r, const HitInfo &hitInf,
               Vec3 &attenuation, Ray &scattered) const {
    attenuation = albedo_;
    scattered = {hitInf.p,
                 normalize(hitInf.n + Vec3(sphericalRand(rng)))};
    return true;
  }

private:
  Vec3 albedo_;
};

class Checker final : public Material {
public:
  Checker(Vec3 colorA, Vec3 colorB, double scale)
      : Material(Kind::Checker), colorA_(colorA), colorB_(colorB),
        scale_(scale) {}
  bool scatter(pcg32 &rng, const Ray &r, const HitInfo &hitInf,
               Vec3 &attenuation, Ray &scattered) const {
    auto p = hitInf.p;
    // Small bias keeps points on a cell boundary (e.g. the y=0 floor) in the
    // same cell regardless of floating-point rounding.
    int ix = static_cast<int>(std::floor(p.x * scale_ + 1e-6));
    int iy = static_cast<int>(std::floor(p.y * scale_ + 1e-6));
    int iz = static_cast<int>(std::floor(p.z * scale_ + 1e-6));
    attenuation = ((ix + iy + iz) & 1) ? colorA_ : colorB_;
    scattered = {hitInf.p,
                 normalize(hitInf.n + Vec3(sphericalRand(rng)))};
    return true;
  }

private:
  Vec3 colorA_, colorB_;
  double scale_;
};

class Dielectric final : public Material {
public:
  Dielectric() : Material(Kind::Dielectric) {}
  bool scatter(pcg32 &rng, const Ray &r, const HitInfo &hitInf,
               Vec3 &attenuation, Ray &scattered) const {
    attenuation = {1.0, 1.0, 1.0};
    double ri = hitInf.frontFace ? 1 / 1.5 : 1.5;

    double cosTheta = fmin(1.0f, dot(-normalize(r.dir_), hitInf.n));
    double sinTheta = sqrt(1 - cosTheta * cosTheta);

    if (ri * sinTheta > 1.0 ||
        reflectance(cosTheta, ri) > randomDouble(rng, 0, 1)) {
      Vec3 reflected = normalize(reflect(r.dir_, hitInf.n));
      scattered = {hitInf.p, reflected};
      return true;
    }

    Vec3 refraction = normalize(refract(normalize(r.dir_), hitInf.n, ri));
    scattered = {hitInf.p, refraction};
    return true;
  }

private:
  static double reflectance(double cosine, double refractionIndex) {
    // Use Schlick's approximation for reflectance.
    auto r0 = (1 - refractionIndex) / (1 + refractionIndex);
    r0 = r0 * r0;
    return r0 + (1 - r0) * std::pow((1 - cosine), 5);
  }
};

// Manual dispatch to the concrete material; defined after the derived classes
// because their scatter() overloads hide this one.
inline bool Material::scatter(pcg32 &rng, const Ray &r, const HitInfo &hitInf,
                              Vec3 &attenuation, Ray &scattered) const {
  switch (kind_) {
  case Kind::Lambert:
    return static_cast<const Lambert *>(this)->scatter(rng, r, hitInf,
                                                       attenuation, scattered);
  case Kind::Metal:
    return static_cast<const Metal *>(this)->scatter(rng, r, hitInf,
                                                     attenuation, scattered);
  case Kind::Dielectric:
    return static_cast<const Dielectric *>(this)->scatter(
        rng, r, hitInf, attenuation, scattered);
  case Kind::Solid:
    return static_cast<const Solid *>(this)->scatter(rng, r, hitInf,
                                                     attenuation, scattered);
  case Kind::Checker:
    return static_cast<const Checker *>(this)->scatter(rng, r, hitInf,
                                                       attenuation, scattered);
  }
  return false;
}
