#pragma once
// Звук внутри трубы: низкий рёв свода, шлепки падающей губы, мягкий отзвук и выдох на выезде. Файлов нет, всё считается на лету.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace crest {

class Barrel {
public:
	/** Громкость частей: рёв, падающая вода, выдох */
	float roarLevel = 0.72f, curtainLevel = 0.9f, spitLevel = 0.6f;

	void Start(double sampleRate) { rate = float(sampleRate); }

	/** inside — доля «в трубе», size — размер волны 0–1, speed — скорость по воде, м/с; under — доля «под водой» */
	void Generate(float* out, int n, float inside, float size, float speed, float under) {
		const float dt = n / rate;
		slow += (inside - slow) * (1 - std::exp(-dt / 0.9f));
		// Выдох: вода выталкивает воздух вслед вылетевшему сёрферу. Только после настоящего проезда
		const float leaving = std::max(0.f, slow - inside);
		time = inside > 0.6f ? time + dt : inside < 0.1f && slow < 0.05f ? 0 : time;
		const float breath = leaving * std::min(1.f, time / 1.2f) * (1 - under);
		if (inside < 0.002f && breath < 0.002f && tail <= 0) return;
		if (inside > 0.01f || breath > 0.01f) tail = 3;

		const float heave = 0.5f * Wander(drift[0], dt, 1.9f) + 0.3f * Wander(drift[1], dt, 0.6f) + 0.2f * Wander(drift[2], dt, 0.22f), sway = 0.4f * (Wander(drift[3], dt, 2.6f) - 0.5f);
		const float fast = std::min(1.f, speed / 16), open = 1 - 0.85f * under;
		const float wantRoar = 0.085f * inside * (0.6f + 0.4f * size) * (0.55f + 0.9f * heave) * open, wantFall = 0.013f * inside * (0.6f + 0.8f * heave) * open;
		const float wantAir = 0.20f * breath + 0.02f * inside * fast * open;
		const float smooth = One(10), cut = One(150 + 260 * heave), hush = One(2300), body = One(480), airCut = One(260 + 900 * breath), bass = One(48);

		// Шлепки: губа падает не сплошь, а кусками, то ближе, то дальше
		slaps += dt * (26 + 40 * heave) * inside * open;
		while (slaps > 1) {
			slaps -= 1;
			Slap& s = pool[next++ % Slaps];
			const float u = Uni(), big = u * u * u;
			s = Slap();
			s.t = -Uni() * dt;
			s.power = (0.010f + 0.055f * big) * (0.5f + Uni());
			s.rise = 0.002f + 0.006f * Uni();
			s.fall = 0.012f + 0.055f * big + 0.02f * Uni();
			s.cut = One(1700 * std::pow(0.22f, big) * (0.6f + 0.9f * Uni()));
			s.pan = Uni() * 2 - 1;
		}

		for (int i = 0; i < n; i++) {
			roar += (wantRoar - roar) * smooth; fall += (wantFall - fall) * smooth; air += (wantAir - air) * smooth;
			float mix[2] = {}, wet[2] = {};
			for (Slap& s : pool) {
				if (s.t > s.fall * 7) continue;
				s.t += 1 / rate;
				if (s.t < 0) continue;
				s.a += (White() - s.a) * s.cut; s.b += (s.a - s.b) * s.cut;
				const float x = s.b * s.power * std::min(1.f, s.t / s.rise) * std::exp(-s.t / s.fall) * (0.5f / std::sqrt(s.cut));
				mix[0] += x * (1 - 0.8f * s.pan); mix[1] += x * (1 + 0.8f * s.pan);
			}
			const float both = White();
			for (int c = 0; c < 2; c++) {
				Ear& e = ear[c];
				const float w = White() * 0.8f + both * 0.4f;
				e.p0 = 0.99765f * e.p0 + w * 0.0990460f; e.p1 = 0.96300f * e.p1 + w * 0.2965164f; e.p2 = 0.57000f * e.p2 + w * 1.0526913f;
				const float pink = e.p0 + e.p1 + e.p2 + w * 0.1848f;
				e.r0 += (pink - e.r0) * cut; e.r1 += (e.r0 - e.r1) * cut; e.r2 += (e.r1 - e.r2) * bass;
				e.h0 += (pink - e.h0) * body; e.h1 += (pink - e.h0 - e.h1) * hush;
				e.a0 += (pink - e.a0) * airCut; e.a1 += (e.a0 - e.a1) * airCut; e.a2 += (e.a1 - e.a2) * bass;
				mix[c] = (e.r1 - e.r2) * roar * roarLevel * (1 + (c ? sway : -sway)) + (e.h1 * fall + mix[c] * 0.75f) * curtainLevel + (e.a1 - e.a2) * air * spitLevel;
				wet[c] = mix[c];
			}
			// Отзвук свода: восемь путей разной длины, поэтому слышен объём, а не «ведро»
			float sum = 0, tap[Lines];
			for (int k = 0; k < Lines; k++) {
				damp[k] += (line[k][(at + Size - Long[k]) & (Size - 1)] - damp[k]) * 0.22f;
				tap[k] = damp[k]; sum += tap[k];
			}
			for (int k = 0; k < Lines; k++) line[k][at] = (tap[k] - sum * (2.f / Lines)) * 0.80f + wet[k & 1] * 0.4f;
			at = (at + 1) & (Size - 1);
			for (int c = 0; c < 2; c++) out[i * 2 + c] += mix[c] + (tap[c] - tap[2 + c] + tap[4 + c] - tap[6 + c]) * 0.45f;
		}
		tail -= dt;
	}

private:
	static constexpr int Slaps = 32, Lines = 8, Size = 4096;
	static constexpr int Long[Lines] = {613, 811, 1049, 1327, 1637, 1987, 2371, 2803};
	struct Slap { float t = 1000, power = 0, rise = 0.003f, fall = 0.02f, cut = 0.1f, pan = 0, a = 0, b = 0; };
	struct Gust { float now = 0.5f, soft = 0.5f, goal = 0.5f, left = 0; };
	struct Ear { float p0 = 0, p1 = 0, p2 = 0, r0 = 0, r1 = 0, r2 = 0, h0 = 0, h1 = 0, a0 = 0, a1 = 0, a2 = 0; };
	Slap pool[Slaps];
	Gust drift[4];
	Ear ear[2];
	float rate = 48000, slow = 0, time = 0, tail = 0, slaps = 0, roar = 0, fall = 0, air = 0;
	float line[Lines][Size] = {}, damp[Lines] = {};
	int next = 0, at = 0;
	uint32_t seed = 0x2B7E1516;

	float Uni() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed >> 8) / 16777216.f; }
	float White() { return Uni() * 2 - 1; }
	float One(float hz) const { return 1 - std::exp(-6.2831853f * std::min(hz, rate * 0.4f) / rate); }
	/** Блуждающее число 0–1 с двойным сглаживанием: без изломов */
	float Wander(Gust& g, float dt, float period) {
		if ((g.left -= dt) <= 0) { g.goal = Uni(); g.left = period * (0.4f + 1.2f * Uni()); }
		const float k = std::min(1.f, dt * 4 / period);
		g.soft += (g.goal - g.soft) * k;
		return g.now += (g.soft - g.now) * k;
	}
};

} // namespace crest
