// 3D vector struct and arithmetic.
// Lives in a header (not the .ino) so it is defined before the function prototypes
// the Arduino build auto-generates at the top of the sketch.
#pragma once

struct Vec3 {
  float x;
  float y;
  float z;
};

inline Vec3 operator+(Vec3 a, Vec3 b)    { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b)    { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(float s, Vec3 v)   { return {s * v.x, s * v.y, s * v.z}; }
inline Vec3 operator*(Vec3 v, float s)   { return s * v; }
inline Vec3 operator/(Vec3 v, float s)   { return {v.x / s, v.y / s, v.z / s}; }
inline Vec3& operator+=(Vec3& a, Vec3 b) { a = a + b; return a; }
inline Vec3& operator-=(Vec3& a, Vec3 b) { a = a - b; return a; }
