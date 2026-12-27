#pragma once
// Единственный источник истины о форме воды. Перенос src/wave/*.ts; шейдерная копия — Shaders/Wave.ush.
//   B(u,z,t) = (X(t) + S·px(u,σ),  H(t)·e(z)·py(u,σ),  z)      — волна
//   P = B + m(B.x)·G(B.x, B.z, t)                               — плюс фон Герстнера
// Скорость воды: v = ∂P/∂t − q/|∂B/∂u| · ∂P/∂u, q² = c² − 2·g·y (Бернулли).
#include "Math.h"

namespace crest {

struct WaveParams {
	double height = 9, depth = 9 / 1.15, steepness = 1, peelSpeed = 10, wind = 3;
	/** Спот «Гигант»: H/d = 1.15, фронт бежит на 0.78 скорости волны */
	static WaveParams Giant(double h) {
		WaveParams p;
		p.height = h; p.depth = h / 1.15; p.steepness = 1; p.wind = 3;
		p.peelSpeed = 0.78 * std::sqrt(9.81 * (p.depth + h));
		return p;
	}
};

namespace wave {
constexpr double Gravity = 9.81, BreakRatio = 0.78, DeepFactor = 2.4, ApproachTime = 12, FadeInTime = 6, FadeOutTime = 8;
constexpr double CrestHalfLength = 260, PeakRadius = 7, MinFlow = 0.25, ChopDamping = 0.7, ChopDampingRadius = 3;
constexpr double BreakStartDistance = -3;
constexpr int Knots = 7, Waves = 7, Points = 25, Stages = 6, Segments = Points - 3;
constexpr double UCrest = 8.5, UTip = 12, UFoot = 18;
/** Расстояние за фронтом обрушения (в H) → стадия: вал, стенка, губа, труба, обрушение, пена */
constexpr double KnotTable[Knots][2] = {{-14, 0}, {-7, 1}, {-3, 2}, {-0.8, 2.9}, {3.2, 3.1}, {5.6, 4}, {9, 5}};
/** Длина, амплитуда, угол, острота */
constexpr double Swell[Waves][4] = {{62, 0.16, 8, 0.6}, {38, 0.1, -21, 0.6}, {23, 0.065, 34, 0.6}, {14.5, 0.045, -47, 0.7}, {9.3, 0.032, 63, 0.7}, {6.1, 0.022, -12, 0.7}, {4.2, 0.015, 97, 0.7}};
#define CREST_BACK {-13, 0}, {-11, 0}, {-9, 0}
#define CREST_SLOPE {-7, 0.02}, {-5.2, 0.08}, {-3.7, 0.2}
#define CREST_FRONT {7, 0}, {9, 0}, {11, 0}
constexpr double Profile[Stages][Points][2] = {
	{CREST_BACK, {-7, 0.0}, {-5.2, 0.03}, {-3.7, 0.12}, {-2.5, 0.31}, {-1.5, 0.58}, {-0.7, 0.83}, {-0.1, 0.94},
		{0.3, 0.95}, {0.6, 0.91}, {0.88, 0.84}, {1.14, 0.75}, {1.4, 0.64}, {1.68, 0.52}, {1.98, 0.39}, {2.32, 0.27},
		{2.74, 0.15}, {3.3, 0.05}, {4.05, -0.02}, {5.2, -0.02}, CREST_FRONT},
	{CREST_BACK, CREST_SLOPE, {-2.4, 0.4}, {-1.35, 0.64}, {-0.5, 0.86}, {0.15, 1.0},
		{0.42, 1.0}, {0.6, 0.95}, {0.74, 0.87}, {0.86, 0.77}, {0.98, 0.66}, {1.11, 0.54}, {1.26, 0.41}, {1.46, 0.27},
		{1.76, 0.13}, {2.25, 0.02}, {3.1, -0.05}, {4.9, -0.04}, CREST_FRONT},
	{CREST_BACK, CREST_SLOPE, {-2.4, 0.4}, {-1.35, 0.66}, {-0.5, 0.9}, {0.2, 1.03},
		{0.65, 1.04}, {0.98, 0.95}, {1.17, 0.8}, {1.16, 0.73}, {0.98, 0.79}, {0.78, 0.74}, {0.7, 0.58}, {0.82, 0.39},
		{1.12, 0.19}, {1.65, 0.03}, {2.7, -0.07}, {4.7, -0.05}, CREST_FRONT},
	{CREST_BACK, CREST_SLOPE, {-2.4, 0.42}, {-1.35, 0.7}, {-0.45, 0.95}, {0.4, 1.08},
		{1.15, 1.06}, {1.72, 0.78}, {2.0, 0.3}, {1.95, -0.1}, {1.66, 0.52}, {1.12, 0.93}, {0.34, 0.86}, {0.02, 0.53},
		{0.36, 0.17}, {1.12, -0.06}, {2.6, -0.11}, {4.7, -0.05}, CREST_FRONT},
	{CREST_BACK, CREST_SLOPE, {-2.4, 0.38}, {-1.35, 0.62}, {-0.5, 0.83}, {0.2, 0.92},
		{0.9, 0.86}, {1.5, 0.64}, {1.95, 0.32}, {2.1, 0.02}, {1.7, 0.14}, {1.3, 0.25}, {1.0, 0.22}, {1.0, 0.08},
		{1.3, -0.04}, {1.9, -0.1}, {3.0, -0.08}, {4.8, -0.04}, CREST_FRONT},
	{CREST_BACK, {-7, 0.01}, {-5.2, 0.05}, {-3.7, 0.14}, {-2.4, 0.28}, {-1.4, 0.42}, {-0.5, 0.52}, {0.2, 0.58},
		{0.7, 0.6}, {1.1, 0.57}, {1.4, 0.48}, {1.6, 0.36}, {1.75, 0.25}, {1.9, 0.16}, {2.05, 0.1}, {2.25, 0.05},
		{2.5, 0.02}, {2.9, 0}, {3.7, -0.02}, {5.0, -0.01}, CREST_FRONT},
};
#undef CREST_BACK
#undef CREST_SLOPE
#undef CREST_FRONT
} // namespace wave

struct WaveSample {
	V3 point, normal{0, 1, 0}, velocity;
	/** Больше нуля — в воздухе, меньше — под водой, м */
	double distance = 0;
	double u = 0, stage = 0;
	/** Координата частицы воды вдоль профиля, м: along + crestX у частицы постоянна */
	double along = 0;
};

struct WaveState {
	double time = std::numeric_limits<double>::quiet_NaN();
	double local = 0, crestX = 0, speed = 0, depth = 0, height = 0, heightRate = 0, ambient = 0, ambientRate = 0, reach = 0, reachRate = 0;
};

/** Жизнь волны: подход с глубины, рост, обрушение, затухание. Чистая функция времени. */
class WaveTimeline {
public:
	double breakTime = std::numeric_limits<double>::infinity(), duration = 0;

	void Build(const WaveParams& params) {
		using namespace wave;
		p = params;
		breakTime = std::numeric_limits<double>::infinity();
		for (double t = 0; t <= ApproachTime + 1; t += 0.01)
			if (RawHeight(t) / DepthAt(t) > BreakRatio) { breakTime = t; break; }
		const double ride = (CrestHalfLength * 0.9) / p.peelSpeed;
		duration = (Breaks() ? breakTime + ride : ApproachTime + 30) + FadeOutTime;
		const int n = static_cast<int>(std::ceil(duration / Dt)) + 2;
		travel.assign(n, 0);
		for (int i = 1; i < n; i++) {
			const double a = (i - 1) * Dt;
			travel[i] = travel[i - 1] + (Dt / 6) * (SpeedAt(a) + 4 * SpeedAt(a + Dt / 2) + SpeedAt(a + Dt));
		}
	}
	bool Breaks() const { return std::isfinite(breakTime); }

	double DepthAt(double t) const { return p.depth * (wave::DeepFactor + (1 - wave::DeepFactor) * Smooth(0, wave::ApproachTime, t)); }
	double HeightAt(double t) const { return RawHeight(t) * (1 - Smooth(duration - wave::FadeOutTime, duration, t)); }
	double SpeedAt(double t) const { return std::sqrt(wave::Gravity * (DepthAt(t) + RawHeight(t))); }

	void Evaluate(double time, WaveState& s) const {
		if (s.time == time) return;
		const double t = time - std::floor(time / duration) * duration, e = 0.01;
		s.time = time; s.local = t;
		s.crestX = CrestX(time);
		s.speed = SpeedAt(t); s.depth = DepthAt(t); s.height = HeightAt(t);
		s.heightRate = (HeightAt(t + e) - HeightAt(t - e)) / (2 * e);
		s.ambient = AmbientAt(t);
		s.ambientRate = (AmbientAt(t + e) - AmbientAt(t - e)) / (2 * e);
		if (Breaks()) { s.reach = wave::BreakStartDistance * p.height + p.peelSpeed * (t - breakTime); s.reachRate = p.peelSpeed; }
		else { s.reach = -1e4; s.reachRate = 0; }
	}

private:
	static constexpr double Dt = 1.0 / 20;
	WaveParams p;
	std::vector<double> travel;

	/** Закон Грина: на мелководье волна растёт как d^(-1/4) */
	double RawHeight(double t) const { return p.height * std::pow(p.depth / DepthAt(t), 0.25) * Smooth(0, wave::FadeInTime, t); }
	double AmbientAt(double t) const { return 0.9 * Smooth(0.3, wave::BreakRatio, RawHeight(t) / DepthAt(t)); }

	double CrestX(double time) const {
		const double cycle = std::floor(time / duration), t = time - cycle * duration;
		const int last2 = static_cast<int>(travel.size()) - 2, i = std::min(last2, static_cast<int>(std::floor(t / Dt)));
		const double f = t / Dt - i, a = travel[i], b = travel[i + 1], ma = SpeedAt(i * Dt) * Dt, mb = SpeedAt((i + 1) * Dt) * Dt, f2 = f * f, f3 = f2 * f;
		const double x = (2 * f3 - 3 * f2 + 1) * a + (f3 - 2 * f2 + f) * ma + (3 * f2 - 2 * f3) * b + (f3 - f2) * mb;
		const double last = duration / Dt;
		const int j = std::min(last2, static_cast<int>(std::floor(last)));
		return cycle * (travel[j] + (travel[j + 1] - travel[j]) * (last - j)) + x;
	}
};

class WaveModel {
public:
	WaveParams params;
	WaveState state;
	WaveTimeline timeline;
	/** Горизонтальный масштаб профиля, м */
	double scaleX = 1;
	double knots[wave::Knots][3] = {};
	/** x, y и путь частицы воды для каждой контрольной точки */
	float table[wave::Stages][wave::Points][3] = {};
	double kx[wave::Waves], kz[wave::Waves], omega[wave::Waves], amp[wave::Waves], phase[wave::Waves], ax[wave::Waves], az[wave::Waves];

	explicit WaveModel(const WaveParams& p) { SetParams(p); }

	void SetParams(const WaveParams& p) {
		using namespace wave;
		params = p;
		timeline.Build(p);
		scaleX = p.height / p.steepness;
		state.time = std::numeric_limits<double>::quiet_NaN();
		BuildKnots();
		BuildTable((2 * p.height) / (p.depth + p.height));
		const double chop = 0.55 + 0.07 * std::abs(p.wind) * (p.wind < 0 ? 1.6 : 0.6);
		for (int i = 0; i < Waves; i++) {
			const double k = 2 * Pi / Swell[i][0], a = Swell[i][2] * Pi / 180;
			kx[i] = k * std::cos(a); kz[i] = k * std::sin(a);
			omega[i] = std::sqrt(Gravity * k);
			amp[i] = Swell[i][1] * chop;
			phase[i] = i * 2.399963;
			ax[i] = Swell[i][3] * amp[i] * std::cos(a); az[i] = Swell[i][3] * amp[i] * std::sin(a);
		}
	}

	void SetTime(double time) { timeline.Evaluate(time, state); }
	double StageAt(double z) { PrepareRow(z); return sigma; }

	/** Z фронта обрушения; side = +1 или −1 */
	double PeelZ(double side) const {
		const double r = std::max(0.0, state.reach) + wave::PeakRadius;
		return side * std::sqrt(r * r - wave::PeakRadius * wave::PeakRadius);
	}

	const WaveSample& SurfaceAt(double u, double z, double time, WaveSample& out) {
		SetTime(time);
		PrepareRow(z);
		Write(u, out);
		out.distance = 0;
		return out;
	}

	/** Ближайшая к position точка воды. Работает и под нависающей губой. */
	const WaveSample& Sample(const V3& position, double time, WaveSample& out) {
		using namespace wave;
		SetTime(time);
		const double S = scaleX;
		PrepareRow(position.z);
		Background(position.x, position.z);
		const double tx = position.x - state.crestX, ty = position.y;
		const double first = table[0][1][0], step = double(table[0][2][0]) - double(table[0][1][0]), last = table[0][Points - 2][0];
		double u = 0;
		if (tx / S <= first) u = (tx / S - first) / step;
		else if (tx / S >= last) u = Segments + (tx / S - last) / step;
		else {
			const double rho = ChopDampingRadius * params.height, bx = gx, by = gy;
			double best = 1e300;
			for (int i = 0; i <= Segments * 4; i++) {
				EvalBase(i / 4.0);
				const double rel = S * px, m = 1 - ChopDamping * std::exp(-(rel * rel) / (rho * rho));
				const double ex = rel + m * bx - tx, ey = state.height * env * py + m * by - ty, d = ex * ex + ey * ey;
				if (d < best) { best = d; u = i / 4.0; }
			}
		}
		double z = position.z, bestU = u, bestZ = z, best = 1e300;
		for (int it = 0; it < 10; it++) {
			if (it > 0) PrepareRow(z);
			EvalSurface(u, nullptr);
			const V3 r = s - position;
			const double d = r.Len2();
			if (d < best) { best = d; bestU = u; bestZ = z; }
			const double uu = du.Len2(), bend = r.x * S * puux + r.y * state.height * env * puuy;
			const double a = std::max(0.15 * uu, uu + bend), b = Dot(du, dz), c = dz.Len2(), e = Dot(r, du), f = Dot(r, dz), det = a * c - b * b;
			if (!(det > 1e-12)) break;
			const double su = Clamp((b * f - c * e) / det, -0.6, 0.6), sz = Clamp((b * e - a * f) / det, -1, 1);
			if (su * su * uu + sz * sz * c < 1e-10) break;
			u += su;
			z += sz;
		}
		PrepareRow(bestZ);
		Write(bestU, out);
		out.distance = std::sqrt(best) * (Dot(position - out.point, out.normal) < 0 ? -1 : 1);
		return out;
	}

private:
	double rowX[wave::Points], rowY[wave::Points], rowA[wave::Points], rowDX[wave::Points], rowDY[wave::Points];
	double rowZ = 0, sigma = 0, sigmaZ = 0, sigmaT = 0, env = 1, envZ = 0;
	double px = 0, py = 0, pa = 0, pux = 0, puy = 0, psx = 0, psy = 0, puux = 0, puuy = 0;
	V3 s, du, dz;
	double gx = 0, gy = 0, gz = 0;
	V3 Gx, Gz, Gt;

	void BuildKnots() {
		using namespace wave;
		const double hold = Clamp(1 + 0.025 * params.wind, 0.7, 1.35);
		for (int i = 0; i < Knots; i++) {
			const double d = KnotTable[i][0];
			knots[i][0] = params.height * (d > 0 ? d * hold : d);
			knots[i][1] = KnotTable[i][1];
			knots[i][2] = 0;
		}
		for (int i = 1; i < Knots - 1; i++) {
			const double h0 = knots[i][0] - knots[i - 1][0], h1 = knots[i + 1][0] - knots[i][0];
			const double s0 = (knots[i][1] - knots[i - 1][1]) / h0, s1 = (knots[i + 1][1] - knots[i][1]) / h1;
			knots[i][2] = (3 * (h0 + h1)) / ((2 * h1 + h0) / s0 + (h1 + 2 * h0) / s1);
		}
	}

	void BuildTable(double relief) {
		using namespace wave;
		for (int k = 0; k < Stages; k++) {
			double along = Profile[k][Points - 1][0];
			for (int i = Points - 1; i >= 0; i--) {
				if (i < Points - 1) {
					const double x = Profile[k][i + 1][0] - Profile[k][i][0], y = Profile[k][i + 1][1] - Profile[k][i][1], mid = (Profile[k][i + 1][1] + Profile[k][i][1]) / 2;
					along -= std::hypot(x, y) / std::sqrt(std::max(1 - relief * mid, 0.16));
				}
				table[k][i][0] = float(Profile[k][i][0]); table[k][i][1] = float(Profile[k][i][1]); table[k][i][2] = float(along);
			}
		}
	}

	void PrepareRow(double z) {
		using namespace wave;
		rowZ = z;
		const double R = PeakRadius, root = std::sqrt(z * z + R * R), dist = state.reach - (root - R);
		double s0 = 0, ds0 = 0;
		if (dist >= knots[Knots - 1][0]) s0 = knots[Knots - 1][1];
		else if (dist > knots[0][0]) {
			int i = 0;
			while (dist >= knots[i + 1][0]) i++;
			const double h = knots[i + 1][0] - knots[i][0], f = (dist - knots[i][0]) / h, f2 = f * f, f3 = f2 * f;
			const double a = knots[i][1], b = knots[i + 1][1], ma = knots[i][2] * h, mb = knots[i + 1][2] * h;
			s0 = (2 * f3 - 3 * f2 + 1) * a + (f3 - 2 * f2 + f) * ma + (3 * f2 - 2 * f3) * b + (f3 - f2) * mb;
			ds0 = ((6 * f2 - 6 * f) * (a - b) + (3 * f2 - 4 * f + 1) * ma + (3 * f2 - 2 * f) * mb) / h;
		}
		const double g = std::max(0.0, 1 - s0 / 2), chain = (1 - state.ambient * g) * ds0;
		sigma = s0 + state.ambient * g * g;
		sigmaZ = (-chain * z) / root;
		sigmaT = chain * state.reachRate + state.ambientRate * g * g;
		const double L = CrestHalfLength, q = z / L, r3 = q * q * q;
		env = 1 / (1 + (r3 * z) / L);
		envZ = (-4 * r3 / L) * env * env;

		const double st = std::min(sigma, Stages - 1 - 1e-6);
		const int j = static_cast<int>(std::floor(st));
		const double f = st - j, f2 = f * f, f3 = f2 * f;
		const double w[4] = {0.5 * (-f3 + 2 * f2 - f), 0.5 * (3 * f3 - 5 * f2 + 2), 0.5 * (-3 * f3 + 4 * f2 + f), 0.5 * (f3 - f2)};
		const double d[4] = {0.5 * (-3 * f2 + 4 * f - 1), 0.5 * (9 * f2 - 10 * f), 0.5 * (-9 * f2 + 8 * f + 1), 0.5 * (3 * f2 - 2 * f)};
		const float(*T[4])[3] = {table[std::max(0, j - 1)], table[j], table[j + 1], table[std::min(Stages - 1, j + 2)]};
		for (int i = 0; i < Points; i++) {
			rowX[i] = w[0] * T[0][i][0] + w[1] * T[1][i][0] + w[2] * T[2][i][0] + w[3] * T[3][i][0];
			rowY[i] = w[0] * T[0][i][1] + w[1] * T[1][i][1] + w[2] * T[2][i][1] + w[3] * T[3][i][1];
			rowA[i] = w[0] * T[0][i][2] + w[1] * T[1][i][2] + w[2] * T[2][i][2] + w[3] * T[3][i][2];
			rowDX[i] = d[0] * T[0][i][0] + d[1] * T[1][i][0] + d[2] * T[2][i][0] + d[3] * T[3][i][0];
			rowDY[i] = d[0] * T[0][i][1] + d[1] * T[1][i][1] + d[2] * T[2][i][1] + d[3] * T[3][i][1];
		}
	}

	void EvalBase(double u) {
		using namespace wave;
		const double uc = Clamp(u, 0, Segments);
		const int i = std::min(Segments - 1, static_cast<int>(std::floor(uc)));
		const double t = uc - i, t2 = t * t, t3 = t2 * t, r = 1 - t;
		const double b[4] = {(r * r * r) / 6, (3 * t3 - 6 * t2 + 4) / 6, (-3 * t3 + 3 * t2 + 3 * t + 1) / 6, t3 / 6};
		const double c[4] = {-r * r / 2, (3 * t2 - 4 * t) / 2, (-3 * t2 + 2 * t + 1) / 2, t2 / 2};
		auto Sum = [i](const double* k, const double* row) { return k[0] * row[i] + k[1] * row[i + 1] + k[2] * row[i + 2] + k[3] * row[i + 3]; };
		pux = Sum(c, rowX); puy = Sum(c, rowY);
		puux = r * rowX[i] + (3 * t - 2) * rowX[i + 1] + (1 - 3 * t) * rowX[i + 2] + t * rowX[i + 3];
		puuy = r * rowY[i] + (3 * t - 2) * rowY[i + 1] + (1 - 3 * t) * rowY[i + 2] + t * rowY[i + 3];
		px = Sum(b, rowX) + (u - uc) * pux;
		py = Sum(b, rowY) + (u - uc) * puy;
		pa = Sum(b, rowA) + (u - uc) * Sum(c, rowA);
		psx = Sum(b, rowDX); psy = Sum(b, rowDY);
	}

	/** На верхней стороне губы вода летит к её кончику, в пене вязнет */
	double FlowFactor(double u) const {
		using namespace wave;
		const double lip = Smooth(1.6, 2.4, sigma) * (1 - Smooth(4, 4.8, sigma));
		const double top = Smooth(UCrest - 1, UCrest + 1, u) * (1 - Smooth(UTip - 1, UTip + 0.5, u));
		const double roll = Smooth(3.4, 4.6, sigma) * Smooth(5, 8, u) * (1 - Smooth(15, 18, u));
		return (1 - 1.6 * lip * top) * (1 - 0.65 * roll);
	}

	/** Волны Герстнера, дисперсия глубокой воды */
	void Background(double x, double z) {
		gx = gy = gz = 0;
		Gx = Gz = Gt = V3();
		for (int i = 0; i < wave::Waves; i++) {
			const double th = kx[i] * x + kz[i] * z - omega[i] * state.time + phase[i], sn = std::sin(th), cs = std::cos(th);
			gx += ax[i] * cs; gy += amp[i] * sn; gz += az[i] * cs;
			const V3 d(-ax[i] * sn, amp[i] * cs, -az[i] * sn);
			Gx += d * kx[i]; Gz += d * kz[i]; Gt += d * -omega[i];
		}
	}

	void EvalSurface(double u, WaveSample* out) {
		using namespace wave;
		EvalBase(u);
		const double S = scaleX, H = state.height, rel = S * px;
		const double bx = state.crestX + rel, by = H * env * py, bux = S * pux, buy = H * env * puy;
		const double bzx = S * psx * sigmaZ, bzy = H * (envZ * py + env * psy * sigmaZ);
		const double rho = ChopDampingRadius * params.height, bell = ChopDamping * std::exp(-(rel * rel) / (rho * rho));
		const double m = 1 - bell, mx = (bell * 2 * rel) / (rho * rho);
		Background(bx, rowZ);
		const V3 D(m * Gx.x + mx * gx, m * Gx.y + mx * gy, m * Gx.z + mx * gz);
		s = {bx + m * gx, by + m * gy, rowZ + m * gz};
		du = {bux * (1 + D.x), buy + bux * D.y, bux * D.z};
		dz = {bzx * (1 + D.x) + m * Gz.x, bzy + bzx * D.y + m * Gz.y, 1 + bzx * D.z + m * Gz.z};
		if (!out) return;
		const double relT = S * psx * sigmaT, btx = state.speed + relT, bty = env * (state.heightRate * py + H * psy * sigmaT);
		const V3 pt(btx + btx * m * Gx.x + relT * mx * gx + m * Gt.x, bty + btx * m * Gx.y + relT * mx * gy + m * Gt.y, btx * m * Gx.z + relT * mx * gz + m * Gt.z);
		const double c = state.speed, low = MinFlow * c;
		const double q = std::sqrt(std::max(c * c - 2 * Gravity * by, low * low)) * FlowFactor(u);
		out->velocity = pt - du * (q / std::max(1e-6, std::hypot(bux, buy)));
	}

	void Write(double u, WaveSample& out) {
		EvalSurface(u, &out);
		out.point = s;
		const V3 n = Cross(dz, du);
		out.normal = n * (1 / std::max(1e-9, n.Len()));
		out.u = u;
		out.stage = sigma;
		out.along = scaleX * pa;
	}
};

} // namespace crest
