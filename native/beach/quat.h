// a rotation
struct Quat {
  float x = 0, y = 0, z = 0, w = 1;

  // from where its three axes point
  static Quat of(Vec3 X, Vec3 Y, Vec3 Z) {
    const float t = X.x + Y.y + Z.z;
    Quat q;
    if (t > 0) {
      const float s = 2 * std::sqrt(t + 1);
      q = { (Y.z - Z.y) / s, (Z.x - X.z) / s, (X.y - Y.x) / s, s / 4 };
    } else if (X.x > Y.y && X.x > Z.z) {
      const float s = 2 * std::sqrt(std::max(1e-9f, 1 + X.x - Y.y - Z.z));
      q = { s / 4, (Y.x + X.y) / s, (Z.x + X.z) / s, (Y.z - Z.y) / s };
    } else if (Y.y > Z.z) {
      const float s = 2 * std::sqrt(std::max(1e-9f, 1 + Y.y - X.x - Z.z));
      q = { (Y.x + X.y) / s, s / 4, (Z.y + Y.z) / s, (Z.x - X.z) / s };
    } else {
      const float s = 2 * std::sqrt(std::max(1e-9f, 1 + Z.z - X.x - Y.y));
      q = { (Z.x + X.z) / s, (Z.y + Y.z) / s, s / 4, (X.y - Y.x) / s };
    }
    return q;
  }

  Vec3 turn(Vec3 v) const {
    const Vec3 a{ y * v.z - z * v.y + w * v.x, z * v.x - x * v.z + w * v.y, x * v.y - y * v.x + w * v.z };
    return { v.x + 2 * (y * a.z - z * a.y), v.y + 2 * (z * a.x - x * a.z), v.z + 2 * (x * a.y - y * a.x) };
  }
};
