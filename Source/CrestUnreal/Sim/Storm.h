#pragma once
// Звук непогоды: дождь из отдельных капель, ветер порывами и гром раскатами. Файлов нет, всё считается на лету.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace crest {

class Storm {
public:
	/** Громкость частей: дождь, ветер, гром */
	float rainLevel = 0.48f, windLevel = 0.42f, thunderLevel = 0.55f;

	void Start(double sampleRate) { rate = float(sampleRate); }

	/** Гром: 1 — рядом, 0.3 — далеко. Один разряд — это несколько ударов из разных мест молнии, они доходят по очереди */
	void Strike(float power) {
		const int count = 6 + int(Uni() * 4);
		float after = 0;
		for (int i = 0; i < Claps; i++) {
			Clap& c = claps[i];
			c = Clap();
			if (i >= count) continue;
			const float late = float(i) / count;
			c.t = -after;
			c.power = power * (i == 0 ? 0.75f : (0.35f + 0.65f * Uni()) * (1 - 0.65f * late));
			c.rise = 0.02f + 0.10f * (1 - power) + 0.10f * late * Uni();
			c.fall = 0.35f + 0.9f * Uni() + 0.8f * late;
			c.cut = One(90 + (120 + 700 * power * power) * (1 - late) * (0.4f + 0.6f * Uni()));
			c.pan = (Uni() * 2 - 1) * 0.6f;
			after += 0.12f + 0.55f * Uni() * (0.6f + late);
		}
		echoLeft = 14;
	}

	/** amount — сила непогоды 0–1; tube, under — доли «в трубе» и «под водой»; air — скорость воздуха, м/с */
	void Generate(float* out, int n, float amount, float tube, float under, float air) {
		if (amount < 0.002f && echoLeft <= 0) return;
		const float dt = n / rate, open = (1 - 0.7f * tube) * (1 - 0.9f * under);
		// Порывы складываются из медленных и быстрых, поэтому не повторяются
		const float slow = Wander(gust[0], dt, 5.0f), mid = Wander(gust[1], dt, 1.3f), quick = Wander(gust[2], dt, 0.35f), blow = 0.5f * slow + 0.33f * mid + 0.17f * quick;
		const float shower = 0.65f + 0.7f * (0.7f * Wander(gust[3], dt, 3.5f) + 0.3f * mid);
		const float wantWash = 0.016f * amount * shower * open, wantWind = 0.105f * amount * (0.25f + 1.3f * blow * blow) * (0.7f + 0.3f * std::min(1.f, air / 18)) * open;
		const float wantCut = One(170 + 620 * blow * blow), smooth = One(12), muffle = One(9000 * std::pow(0.25f, tube) * std::pow(0.04f, under)), side = 0.35f * (Wander(gust[4], dt, 4.0f) - 0.5f);
		const float hush = One(2600 + 1500 * shower), body = One(420), roll = One(7), whisper = One(1500);

		// Капли рядом: редкие заметные, много едва слышных
		drops += dt * 420 * amount * shower * (1 - 0.8f * tube) * (1 - under);
		while (drops > 1) {
			drops -= 1;
			Drop& d = pool[next++ % Drops];
			const float u = Uni(), loud = u * u * u * u;
			d = Drop();
			d.t = -Uni() * dt;
			d.power = (0.012f + 0.085f * loud * loud) * (0.6f + 0.8f * Uni());
			d.fall = 0.0012f + 0.0045f * Uni();
			const float hz = 900 * std::pow(6.f, Uni()) * (1 - 0.35f * loud);
			d.g = std::tan(3.14159265f * hz / rate);
			d.pan = Uni() * 2 - 1;
		}

		for (int i = 0; i < n; i++) {
			wash += (wantWash - wash) * smooth; wind += (wantWind - wind) * smooth; cut += (wantCut - cut) * smooth;
			float mix[2] = {}, boom[2] = {};
			for (Drop& d : pool) {
				if (d.t > d.fall * 7) continue;
				d.t += 1 / rate;
				if (d.t < 0) continue;
				// Широкий фильтр: капля шуршит, а не звенит
				const float k = 1.1f, high = (White() - (k + d.g) * d.a - d.b) / (1 + d.g * (d.g + k));
				float v = d.g * high; const float band = v + d.a; d.a = band + v; v = d.g * band; const float low = v + d.b; d.b = low + v;
				const float x = band * d.power * std::min(1.f, d.t / 0.0004f) * std::exp(-d.t / d.fall);
				mix[0] += x * (1 - 0.7f * d.pan); mix[1] += x * (1 + 0.7f * d.pan);
			}
			const float both = White();
			if (echoLeft > 0) for (Clap& c : claps) {
				if (c.t > c.fall * 7) continue;
				c.t += 1 / rate;
				if (c.t < 0) continue;
				const float level = c.power * std::min(1.f, c.t / c.rise) * std::exp(-c.t / c.fall);
				for (int s = 0; s < 2; s++) {
					c.a[s] += ((both + White()) * 0.7f - c.a[s]) * c.cut;
					c.b[s] += (c.a[s] - c.b[s]) * c.cut;
					boom[s] += c.b[s] * level * (1 + (s ? c.pan : -c.pan)) * c.Lift();
				}
			}
			for (int s = 0; s < 2; s++) {
				Ear& e = ear[s];
				const float w = White() * 0.75f + both * 0.5f;
				// Розовый шум: в нём, как в природе, верха меньше, чем низа
				e.p0 = 0.99765f * e.p0 + w * 0.0990460f; e.p1 = 0.96300f * e.p1 + w * 0.2965164f; e.p2 = 0.57000f * e.p2 + w * 1.0526913f;
				const float pink = e.p0 + e.p1 + e.p2 + w * 0.1848f;
				e.r0 += (pink - e.r0) * body; e.r1 += (pink - e.r0 - e.r1) * hush;
				e.w0 += (pink - e.w0) * cut; e.w1 += (e.w0 - e.w1) * cut; e.w2 += (e.w1 - e.w2) * 0.0145f; // без гула ниже 110 Гц
				e.h += (pink - e.h) * whisper;
				const float breeze = (e.w1 - e.w2) + 0.05f * (e.h - e.r0) * wind * 9;
				// Раскаты: громкость грома дышит неровно, но без ступенек
				e.n0 += (White() - e.n0) * roll; e.n1 += (e.n0 - e.n1) * roll;
				const float rough = std::min(2.2f, 0.45f + std::abs(e.n1) * 62);
				float x = (mix[s] + e.r1 * wash) * rainLevel + breeze * wind * windLevel * (1 + (s ? side : -side));
				boom[s] *= rough * 0.62f;
				e.m += (x - e.m) * muffle;
				mix[s] = e.m;
			}
			// Гром отражается от горы и туч: долгий рассеянный отзвук
			if (echoLeft > 0) {
				echoLeft -= 1 / rate;
				float sum = 0, tap[Lines];
				for (int k = 0; k < Lines; k++) {
					damp[k] += (line[k][(at + Size - Long[k]) & (Size - 1)] - damp[k]) * 0.16f;
					tap[k] = damp[k]; sum += tap[k];
				}
				for (int k = 0; k < Lines; k++) line[k][at] = (tap[k] - sum * (2.f / Lines)) * 0.87f + boom[k & 1] * 0.35f;
				for (int s = 0; s < 2; s++) {
					const float tail = (tap[s] - tap[2 + s] + tap[4 + s] - tap[6 + s]) * 0.55f, dry = boom[s] * 0.8f + tail;
					ear[s].t += (dry - ear[s].t) * thin; // ниже 40 Гц динамики только хрипят
					mix[s] += (dry - ear[s].t) * (1 - 0.6f * under) * amount * thunderLevel;
				}
				at = (at + 1) & (Size - 1);
			}
			out[i * 2] += mix[0]; out[i * 2 + 1] += mix[1];
		}
	}

private:
	static constexpr int Claps = 10, Drops = 48, Lines = 8, Size = 8192;
	static constexpr int Long[Lines] = {2311, 2903, 3413, 4073, 4799, 5501, 6343, 7207};
	struct Clap {
		float t = 1000, power = 0, rise = 0.1f, fall = 1, cut = 0.01f, pan = 0, a[2] = {}, b[2] = {};
		/** Чем ниже срез, тем тише шум после фильтра; возвращаем громкость */
		float Lift() const { return 0.55f / std::sqrt(cut); }
	};
	struct Drop { float t = 1000, power = 0, fall = 0.003f, g = 0.1f, pan = 0, a = 0, b = 0; };
	struct Gust { float now = 0.5f, soft = 0.5f, goal = 0.5f, left = 0; };
	struct Ear { float p0 = 0, p1 = 0, p2 = 0, r0 = 0, r1 = 0, w0 = 0, w1 = 0, w2 = 0, h = 0, n0 = 0, n1 = 0, m = 0, t = 0; };

	Clap claps[Claps];
	Drop pool[Drops];
	Gust gust[5];
	Ear ear[2];
	float rate = 48000, drops = 0, wash = 0, wind = 0, cut = 0.03f, echoLeft = 0;
	static constexpr float thin = 0.0052f;
	float line[Lines][Size] = {}, damp[Lines] = {};
	int next = 0, at = 0;
	uint32_t seed = 0x51F15EED;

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
