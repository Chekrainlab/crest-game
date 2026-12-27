#pragma once
// Спокойная музыка, которая сочиняется на ходу: пэд, бас, электропианино, редкая мелодия, большой зал.
// Ре мажор, 76 ударов в минуту, аккорд держится два такта. Не зависит от движка, проверяется в Tests/sound_test.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace crest {

class Music {
public:
	void Start(double sampleRate) {
		rate = float(sampleRate);
		for (int i = 0; i <= Table; i++) {
			const float p = Tau * i / Table;
			sine[i] = std::sin(p);
			warm[i] = (std::sin(p) + 0.42f * std::sin(2 * p) + 0.20f * std::sin(3 * p) + 0.09f * std::sin(4 * p) + 0.05f * std::sin(5 * p)) * 0.7f;
		}
		for (int k = 0; k < Lines; k++) size[k] = int(Length[k] * rate / 48000);
	}

	/** Прибавляет музыку к парам «лево, право». level — громкость, under — под водой глуше */
	void Generate(float* out, int frames, float level, float under) {
		const float ease = 1 - std::exp(-1 / (0.35f * rate)), cut = 1 - std::exp(-Tau * (under > 0.5f ? 420.f : 6500.f) / rate);
		for (int i = 0; i < frames; i++) {
			if (--wait <= 0) { Tick(); wait += int(rate * 60 / Tempo / 2); }
			loud += (level - loud) * ease;
			float dry[2] = {}, send[2] = {};
			for (Tone& t : tones) if (t.on) Play(t, dry, send);
			// Эхо мелодии: пунктирная четверть, с одной стороны на другую
			const int back = int(rate * 60 / Tempo * 0.75f);
			const float el = echo[0][(ring - back) & Mask], er = echo[1][(ring - back) & Mask];
			echo[0][ring & Mask] = bell[0] + er * 0.42f;
			echo[1][ring & Mask] = bell[1] + el * 0.42f;
			bell[0] = bell[1] = 0;
			dry[0] += el * 0.5f; dry[1] += er * 0.5f;
			send[0] += el * 0.6f; send[1] += er * 0.6f;
			// Зал: восемь линий задержки, перемешанных отражением Хаусхолдера
			float v[Lines], sum = 0;
			for (int k = 0; k < Lines; k++) {
				damp[k] += (hall[k][(ring - size[k]) & Mask] - damp[k]) * 0.32f;
				v[k] = damp[k] * 0.86f;
				sum += v[k];
			}
			for (int k = 0; k < Lines; k++) hall[k][ring & Mask] = v[k] - sum * (2.f / Lines) + send[k & 1] * 0.35f;
			const float wet[2] = {v[0] + v[2] - v[4] + v[6], v[1] - v[3] + v[5] + v[7]};
			ring++;
			for (int c = 0; c < 2; c++) {
				tone[c] += (dry[c] + wet[c] * 0.62f - tone[c]) * cut;
				out[i * 2 + c] += tone[c] * loud;
			}
		}
	}

	/** Номер аккорда с начала, для проверки */
	int Chord() const { return (step - 1) / Steps; }

private:
	static constexpr float Tau = 6.2831853f, Tempo = 76;
	static constexpr int Table = 2048, Lines = 8, Max = 40, Mask = 65535, Steps = 16; // восьмых в аккорде
	static constexpr int Length[Lines] = {2399, 2843, 3251, 3697, 4153, 4643, 5261, 5903};
	enum Kind { Pad, Bass, Keys, Bell };
	struct Tone { bool on = false; Kind kind = Pad; float freq = 0, gain = 0, pan = 0, t = 0, hold = 0, phase = 0, phase2 = 0; };
	/** Бас и четыре голоса; соседние аккорды отличаются на одну-две ноты, поэтому переходы мягкие */
	static constexpr int Chords[8][5] = {
		{38, 57, 61, 64, 66}, // Dmaj9
		{47, 57, 61, 62, 66}, // Bm9
		{43, 57, 59, 62, 66}, // Gmaj9
		{45, 57, 59, 62, 64}, // Asus
		{40, 55, 59, 62, 66}, // Em9
		{42, 54, 57, 61, 64}, // F#m7
		{43, 59, 62, 66, 69}, // Gmaj7
		{45, 57, 59, 62, 64},
	};
	static constexpr int Scale[8] = {69, 71, 74, 76, 78, 81, 83, 86};

	float rate = 48000, loud = 0, tone[2] = {}, damp[Lines] = {}, bell[2] = {};
	float sine[Table + 1] = {}, warm[Table + 1] = {};
	float hall[Lines][Mask + 1] = {}, echo[2][Mask + 1] = {};
	int size[Lines] = {}, step = 0, wait = 1;
	unsigned ring = 0;
	uint32_t seed = 0x1F123BB5;
	Tone tones[Max];
	// Мотив: где в четырёх тактах звучат ноты и на какой ступени; повторяется, пока не сменится часть
	bool motif[Steps * 2] = {};
	int degree[Steps * 2] = {};

	float Uni() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed >> 8) / 16777216.f; }
	static float Hz(float note) { return 440 * std::pow(2.f, (note - 69) / 12); }
	float Look(const float* table, float& phase, float freq) {
		phase += freq / rate;
		phase -= std::floor(phase);
		const float x = phase * Table;
		const int i = std::min(int(x), Table - 1);
		return table[i] + (table[i + 1] - table[i]) * (x - i);
	}

	void Add(Kind kind, float note, float gain, float pan, float hold, float late = 0) {
		Tone* best = &tones[0];
		for (Tone& t : tones) { if (!t.on) { best = &t; break; } if (t.t > best->t) best = &t; }
		*best = Tone();
		best->on = true; best->kind = kind; best->freq = Hz(note); best->gain = gain; best->pan = pan; best->hold = hold; best->t = -late;
		best->phase2 = Uni();
	}

	void Compose() {
		int at = 2 + int(Uni() * 3);
		for (bool& b : motif) b = false;
		for (int i = 0; i < Steps * 2; i++) {
			if (Uni() < (i % 4 == 0 ? 0.42f : i % 2 == 0 ? 0.24f : 0.07f) && !(i && motif[i - 1]) && i % Steps < 13) {
				motif[i] = true;
				at = std::clamp(at + int(std::floor(Uni() * 5)) - 2, 0, 7);
			}
			degree[i] = at;
		}
		motif[2] = true;
	}

	/** Одна восьмая */
	void Tick() {
		const int chord = step / Steps, in = step % Steps, part = (chord + 4) / 8 % 4; // мелодия вступает секунд через 25
		const int* c = Chords[chord % 8];
		const float bar = 60 / Tempo * 8; // секунд в аккорде
		if (in == 0) {
			if ((chord + 4) % 8 == 0 || chord == 0) Compose();
			for (int i = 1; i < 5; i++) Add(Pad, float(c[i]), 0.058f, (i - 2.5f) * 0.5f, bar);
			Add(Bass, float(c[0]), 0.20f, 0, bar * 0.8f);
			if (chord > 1) Add(Bass, float(c[0]), 0.07f, 0, bar * 0.3f, 60 / Tempo * 5);
		}
		// Электропианино: ломаный аккорд с пропусками, чуть неровно, как живая рука
		if (chord > 0) {
			static constexpr int Order[16] = {1, 3, 2, 4, 3, 2, 4, 3, 1, 3, 4, 2, 3, 4, 2, 3};
			const float chance = in == 0 ? 1.f : part == 3 ? (in % 4 == 0 ? 0.6f : 0.f) : in % 2 == 0 ? 0.72f : 0.3f;
			if (Uni() < chance) {
				const int o = Order[in];
				Add(Keys, float(c[o] + (Uni() < 0.18f ? 12 : 0)), (0.135f + 0.05f * Uni()) * (in % 8 == 0 ? 1.15f : 0.85f), (o - 2.5f) * 0.4f, 1, 0.03f * Uni());
			}
		}
		// Мелодия вступает со второй части, в последней молчит
		if (part == 1 || part == 2) {
			const int m = step % (Steps * 2);
			if (motif[m] && Uni() < 0.9f) {
				int note = Scale[degree[m]];
				if (in % 4 == 0) { // на сильной доле — ближайшая нота аккорда
					int best = 99, from = note;
					for (int i = 1; i < 5; i++) for (int up = 0; up <= 24; up += 12) if (std::abs(c[i] + up - from) < std::abs(best - from)) best = c[i] + up;
					note = best;
				}
				Add(Bell, float(note), 0.120f + 0.03f * Uni(), (Uni() - 0.5f) * 0.7f, 1, 0.02f * Uni());
			}
		}
		step++;
	}

	void Play(Tone& t, float* dry, float* send) {
		t.t += 1 / rate;
		if (t.t < 0) return;
		float l, r, wet;
		if (t.kind == Pad) {
			// Дыхание пэда: плавный вход и выход внахлёст, два чуть расстроенных голоса
			const float e = std::min(1.f, t.t / 2.4f), f = t.t > t.hold ? 1 - (t.t - t.hold) / 3.2f : 1;
			if (f <= 0) { t.on = false; return; }
			const float env = e * e * (3 - 2 * e) * f * f * (3 - 2 * f) * t.gain * (0.86f + 0.14f * std::sin(t.t * 1.1f + t.pan * 5));
			l = Look(warm, t.phase, t.freq * 0.9988f) * env; r = Look(warm, t.phase2, t.freq * 1.0012f) * env;
			const float mid = (l + r) * 0.3f;
			l = l * 0.8f + mid; r = r * 0.8f + mid;
			wet = 0.7f;
		} else if (t.kind == Bass) {
			const float e = std::min(1.f, t.t / 0.09f), f = t.t > t.hold ? 1 - (t.t - t.hold) / 0.9f : 1;
			if (f <= 0) { t.on = false; return; }
			l = r = Look(warm, t.phase, t.freq) * e * f * f * t.gain * (0.45f + 0.55f * std::exp(-t.t * 0.6f));
			wet = 0.08f;
		} else {
			const bool keys = t.kind == Keys;
			const float slow = keys ? 0.9f + t.freq * 0.0016f : 1.5f, env = std::min(1.f, t.t / (keys ? 0.006f : 0.018f)) * std::exp(-t.t * slow) * t.gain;
			if (t.t > 0.2f && env < 0.0002f) { t.on = false; return; }
			// Мягкая частотная модуляция: в начале ноты звонче, потом чистый тон
			const float mod = Look(sine, t.phase2, t.freq * (keys ? 1.f : 2.f)) * (keys ? 0.9f * std::exp(-t.t * 3.5f) + 0.12f : 0.35f * std::exp(-t.t * 5));
			t.phase += t.freq / rate;
			t.phase -= std::floor(t.phase);
			const float x = std::sin(Tau * t.phase + mod) * env, side = t.pan * (keys ? 1 + 0.3f * std::sin(t.t * 4.5f) : 1.f);
			l = x * (1 - side * 0.6f); r = x * (1 + side * 0.6f);
			wet = keys ? 0.45f : 0.7f;
			if (!keys) { bell[0] += l * 0.5f; bell[1] += r * 0.5f; }
		}
		dry[0] += l; dry[1] += r;
		send[0] += l * wet; send[1] += r * wet;
	}
};

} // namespace crest
