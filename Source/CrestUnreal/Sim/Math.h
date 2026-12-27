#pragma once
// Математика симуляции. Оси: +X — ход волны к берегу, +Y — вверх, Z — вдоль гребня. Единицы СИ.
// Файлы папки Sim не зависят от Unreal: их же собирает Tests/sim_test.cpp для сверки с браузерной версией.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace crest {

constexpr double Pi = 3.141592653589793;

inline double Clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
inline double Mix(double a, double b, double t) { return a + (b - a) * t; }
inline double Smooth(double a, double b, double x) { const double t = Clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
inline double Sign(double x) { return x > 0 ? 1 : x < 0 ? -1 : 0; }

struct V3 {
	double x = 0, y = 0, z = 0;
	V3() = default;
	V3(double X, double Y, double Z) : x(X), y(Y), z(Z) {}
	V3 operator+(const V3& b) const { return {x + b.x, y + b.y, z + b.z}; }
	V3 operator-(const V3& b) const { return {x - b.x, y - b.y, z - b.z}; }
	V3 operator-() const { return {-x, -y, -z}; }
	V3 operator*(double s) const { return {x * s, y * s, z * s}; }
	V3 operator/(double s) const { return {x / s, y / s, z / s}; }
	V3& operator+=(const V3& b) { x += b.x; y += b.y; z += b.z; return *this; }
	V3& operator-=(const V3& b) { x -= b.x; y -= b.y; z -= b.z; return *this; }
	V3& operator*=(double s) { x *= s; y *= s; z *= s; return *this; }
	double Len2() const { return x * x + y * y + z * z; }
	double Len() const { return std::sqrt(Len2()); }
	V3 Unit() const { const double l = Len(); return l > 0 ? *this / l : *this; }
};
inline double Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 Mix(const V3& a, const V3& b, double t) { return a + (b - a) * t; }

struct Quat {
	double x = 0, y = 0, z = 0, w = 1;
	Quat() = default;
	Quat(double X, double Y, double Z, double W) : x(X), y(Y), z(Z), w(W) {}
	Quat Conj() const { return {-x, -y, -z, w}; }
	Quat Unit() const { const double l = std::sqrt(x * x + y * y + z * z + w * w); return l > 0 ? Quat(x / l, y / l, z / l, w / l) : Quat(); }
	Quat operator*(const Quat& b) const {
		return {x * b.w + w * b.x + y * b.z - z * b.y, y * b.w + w * b.y + z * b.x - x * b.z, z * b.w + w * b.z + x * b.y - y * b.x, w * b.w - x * b.x - y * b.y - z * b.z};
	}
	V3 Rotate(const V3& v) const {
		const V3 q(x, y, z), t = Cross(q, v) * 2;
		return v + t * w + Cross(q, t);
	}
	static Quat Axis(const V3& a, double angle) { const double s = std::sin(angle / 2); return {a.x * s, a.y * s, a.z * s, std::cos(angle / 2)}; }
	/** Столбцы матрицы поворота: образы осей X, Y, Z */
	static Quat Basis(const V3& f, const V3& u, const V3& r) {
		const double trace = f.x + u.y + r.z;
		Quat q;
		if (trace > 0) {
			const double s = 0.5 / std::sqrt(trace + 1);
			q = {(u.z - r.y) * s, (r.x - f.z) * s, (f.y - u.x) * s, 0.25 / s};
		} else if (f.x > u.y && f.x > r.z) {
			const double s = 2 * std::sqrt(1 + f.x - u.y - r.z);
			q = {0.25 * s, (u.x + f.y) / s, (r.x + f.z) / s, (u.z - r.y) / s};
		} else if (u.y > r.z) {
			const double s = 2 * std::sqrt(1 + u.y - f.x - r.z);
			q = {(u.x + f.y) / s, 0.25 * s, (r.y + u.z) / s, (r.x - f.z) / s};
		} else {
			const double s = 2 * std::sqrt(1 + r.z - f.x - u.y);
			q = {(r.x + f.z) / s, (r.y + u.z) / s, 0.25 * s, (f.y - u.x) / s};
		}
		return q.Unit();
	}
	static Quat Slerp(const Quat& a, Quat b, double t) {
		double c = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
		if (c < 0) { c = -c; b = {-b.x, -b.y, -b.z, -b.w}; }
		double p = 1 - t, q = t;
		if (c < 0.9995) { const double h = std::acos(c), s = std::sin(h); p = std::sin(p * h) / s; q = std::sin(q * h) / s; }
		return Quat(a.x * p + b.x * q, a.y * p + b.y * q, a.z * p + b.z * q, a.w * p + b.w * q).Unit();
	}
};

/** Быстрый генератор случайных чисел 0…1 для брызг и падения */
struct Random {
	uint32_t s = 2463534242u;
	double operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * (1.0 / 4294967296.0); }
	double Both(double k) { return ((*this)() - 0.5) * 2 * k; }
};

} // namespace crest
