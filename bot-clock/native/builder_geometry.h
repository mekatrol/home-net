#pragma once
// Builder digit and limb geometry.
#include <algorithm>
#include <cmath>
namespace botclock {
struct BuilderPoint {
  float x, y;
};
struct BuilderBar {
  float x, y, angle;
};
constexpr int builderGround = 92;
constexpr int builderTop = builderGround - 45;
constexpr int builderDigitX[] = {4, 34, 73, 103};
constexpr unsigned char builderMasks[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d,
                                          0x7d, 0x07, 0x7f, 0x6f, 0x40};
inline BuilderBar builderSlot(int d, int s) {
  float x = builderDigitX[d], center = x + 12.5f, left = x + 2.5f, right = x + 22.5f;
  constexpr float vertical = 1.57079632679f;
  switch (s) {
    case 0:
      return {center, builderTop + 2.5f, 0};
    case 1:
      return {right, builderTop + 12.5f, vertical};
    case 2:
      return {right, builderTop + 32.5f, vertical};
    case 3:
      return {center, builderTop + 42.5f, 0};
    case 4:
      return {left, builderTop + 32.5f, vertical};
    case 5:
      return {left, builderTop + 12.5f, vertical};
    default:
      return {center, builderTop + 22.5f, 0};
  }
}
// Two-bone inverse kinematics used for arms and legs.
inline void builderIK(BuilderPoint a, BuilderPoint b, float l1, float l2, float side,
                      BuilderPoint& joint, BuilderPoint& end) {
  float dx = b.x - a.x, dy = b.y - a.y, distance = std::sqrt(dx * dx + dy * dy),
        maxDistance = l1 + l2 - .01f;
  if (distance > maxDistance) {
    b = {a.x + dx / distance * maxDistance, a.y + dy / distance * maxDistance};
    dx = b.x - a.x;
    dy = b.y - a.y;
    distance = maxDistance;
  }
  distance = std::max(distance, .01f);
  float along = (l1 * l1 - l2 * l2 + distance * distance) / (2 * distance);
  float height = std::sqrt(std::max(0.f, l1 * l1 - along * along)),
        px = a.x + dx * along / distance, py = a.y + dy * along / distance;
  BuilderPoint j1{px - dy * height / distance, py + dx * height / distance};
  BuilderPoint j2{px + dy * height / distance, py - dx * height / distance};
  float score1 = side ? (j1.x - px) * side : j1.y, score2 = side ? (j2.x - px) * side : j2.y;
  joint = score1 >= score2 ? j1 : j2;
  end = b;
}
}  // namespace botclock
