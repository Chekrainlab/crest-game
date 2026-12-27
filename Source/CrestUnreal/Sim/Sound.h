#pragma once
// Весь звук игры создаётся на лету из шума: файлов нет. Не зависит от движка, проверяется в Tests/sound_test.cpp.
// Hear/Set/Splash/Chime зовёт игра, Generate — звуковой поток; между ними только атомарные переменные.
#include "Barrel.h"
#include "Music.h"
#include "Session.h"
#include "Storm.h"
#include <atomic>

namespace crest {

/** Что слышно сейчас; доли 0–1, если не сказано иное */
struct Soundscape {
	enum { Near, Size, Speed, Contact, Turn, Tube, Under, Pan, Air, Master, Tune, Rain, Count };
	float v[Count] = {};
};

class Synth {
public:
	void Start(double sampleRate) { rate = float(sampleRate); music.Start(sampleRate); storm.Start(sampleRate); barrel.Start(sampleRate); }

	/** Состояние заезда → громкости. pan: где на экране ломается волна, −1 слева, +1 справа */
	static Soundscape Hear(const Session& s, const Surfboard& b, double height, double headDepth, double pan, double sea, double music) {
		Soundscape o;
		const double breaking = Smooth(0.6, 2.2, s.stage), gap = std::max(0.0, s.gap) / (10 + 5.5 * height);
		o.v[Soundscape::Near] = float(Clamp(std::max(0.75 * breaking, 1 / (1 + std::pow(gap, 1.5))), 0, 1));
		o.v[Soundscape::Size] = float(std::min(1.0, 0.3 + height * 0.078));
		o.v[Soundscape::Speed] = float(std::min(b.waterSpeed, 25.0));
		o.v[Soundscape::Contact] = float(b.airTime > 0.05 || b.loose ? 0 : std::min(1.0, b.wetted * 4));
		o.v[Soundscape::Turn] = float(Clamp((std::abs(b.Roll()) - 0.15) * std::min(2.0, b.load) * b.waterSpeed / 12, 0, 1));
		o.v[Soundscape::Tube] = float(s.tubeBlend);
		o.v[Soundscape::Under] = float(Smooth(0, 0.25, headDepth));
		o.v[Soundscape::Pan] = float(Clamp(pan, -1, 1));
		o.v[Soundscape::Air] = float(std::min(b.velocity.Len(), 30.0));
		o.v[Soundscape::Master] = float(sea);
		o.v[Soundscape::Tune] = float(music);
		return o;
	}
	void Set(const Soundscape& s) { for (int i = 0; i < Soundscape::Count; i++) want[i].store(s.v[i], std::memory_order_relaxed); }
	/** Всплеск: падение, приземление */
	void Splash(double power) { Push(float(power)); }
	/** Гром: 1 — рядом, 0.3 — далеко */
	void Thunder(double power) { Push(-100.f - float(power)); }
	/** Две ноты: можно вставать (0), заезд пройден (7) */
	void Chime(int step) { Push(-1.f - float(step)); }
	/** Наибольшая громкость с прошлого вопроса, для проверки */
	float Peak() { return peak.exchange(0); }

	/** Пишет frames пар «лево, право» */
	void Generate(float* out, int frames) {
		for (int at = 0; at < frames; at += Block) Chunk(out + at * 2, std::min(int(Block), frames - at));
	}

private:
	static constexpr int Block = 32, Voices = 6, Queue = 16;
	static constexpr float Tau = 6.2831853f;
	/** Море — тихий фон под музыку: примерно на 13 дБ тише неё */
	static constexpr float Sea = 0.20f;

	/** Фильтр второго порядка, устойчивый при быстрой смене частоты */
	struct Filter {
		float a = 0, b = 0, low = 0, band = 0, high = 0;
		void Run(float x, float g, float k) {
			high = (x - (k + g) * a - b) / (1 + g * (g + k));
			float v = g * high; band = v + a; a = band + v;
			v = g * band; low = v + b; b = low + v;
			band *= k;
		}
	};
	/** Плавно блуждающее число 0–1: порывы, раскаты, шлепки */
	struct Drift {
		float now = 0.5f, goal = 0.5f, left = 0;
		float Run(Synth& s, float dt, float period) {
			if ((left -= dt) <= 0) { goal = s.Uni(); left = period * (0.4f + 1.2f * s.Uni()); }
			return now += (goal - now) * std::min(1.f, dt * 3.5f / period);
		}
	};
	struct Burst { float t = 100, power = 0, pan = 0; Filter f[2]; };
	struct Note { float t = 100, freq = 0, phase = 0; };
	struct Bubble { float t = 100, freq = 0, phase = 0, life = 0.1f, pan = 0; };
	struct Side {
		float brown = 0;
		Filter rumble, thunder, crash, foam, hiss, slap, spray, wind, tone, floor;
		float comb[4][4096] = {}, damp[4] = {};
	};

	std::atomic<float> want[Soundscape::Count] = {}, peak{0};
	std::atomic<float> events[Queue] = {};
	std::atomic<unsigned> written{0};
	unsigned done = 0;
	float have[Soundscape::Count] = {};
	Music music;
	float rate = 48000;
	uint32_t seed = 0x9E3779B9;
	Side sides[2];
	Drift surge, roll, gust, chop, flutter, lean;
	Burst bursts[Voices];
	Note notes[Voices];
	Bubble bubbles[Voices];
	Storm storm;
	Barrel barrel;
	int nextBurst = 0, nextNote = 0, nextBubble = 0, ring = 0;

	float Uni() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed >> 8) / 16777216.f; }
	float White() { return Uni() * 2 - 1; }
	float G(float hz) const { return std::tan(3.14159265f * std::min(hz, rate * 0.45f) / rate); }
	void Push(float e) {
		const unsigned w = written.load(std::memory_order_relaxed);
		events[w % Queue].store(e, std::memory_order_relaxed);
		written.store(w + 1, std::memory_order_release);
	}

	void Take() {
		const unsigned w = written.load(std::memory_order_acquire);
		if (w - done > Queue) done = w - Queue;
		for (; done != w; done++) {
			const float e = events[done % Queue].load(std::memory_order_relaxed);
			if (e <= -100) storm.Strike(-100 - e);
			else if (e >= 0) {
				Burst& b = bursts[nextBurst++ % Voices];
				b = Burst();
				b.t = 0; b.power = e; b.pan = White() * 0.3f;
			} else for (int i = 0; i < 2; i++) {
				Note& n = notes[nextNote++ % Voices];
				n = Note();
				n.t = -0.07f * i;
				n.freq = 392 * std::pow(2.f, (-1 - e + i * 7) / 12);
			}
		}
	}

	void Chunk(float* out, int n) {
		using S = Soundscape;
		Take();
		const float dt = Block / rate;
		static constexpr float Lag[S::Count] = {0.25f, 0.3f, 0.07f, 0.03f, 0.05f, 0.15f, 0.05f, 0.3f, 0.2f, 0.06f, 0.4f, 0.8f};
		for (int i = 0; i < S::Count; i++) have[i] += (want[i].load(std::memory_order_relaxed) - have[i]) * (1 - std::exp(-dt / Lag[i]));
		const float near_ = have[S::Near], size = have[S::Size], speed = have[S::Speed], contact = have[S::Contact], turn = have[S::Turn];
		const float tube = have[S::Tube], under = have[S::Under], pan = have[S::Pan], air = have[S::Air], master = have[S::Master];

		// Раскаты: вода падает не ровно, а порциями
		const float heave = 0.75f + 0.5f * surge.Run(*this, dt, 0.9f), crack = roll.Run(*this, dt, 0.13f), blow = gust.Run(*this, dt, 1.4f);
		const float knock = chop.Run(*this, dt, 0.045f), shake = flutter.Run(*this, dt, 0.08f), sway = lean.Run(*this, dt, 2.5f) - 0.5f;
		const float fast = std::min(1.3f, speed / 14), windy = std::min(1.2f, air / 18);

		const float vRumble = (0.40f + 0.9f * near_) * size * heave, vThunder = 1.2f * near_ * near_ * size * (0.5f + 0.9f * crack);
		const float vCrash = 0.8f * near_ * size * (0.55f + 0.5f * heave) * (0.75f + 0.5f * crack), vFoam = 0.16f * (0.25f + near_) * size;
		const float vHiss = 0.10f * fast * contact * (0.75f + 0.5f * shake), vSlap = 0.7f * fast * contact * knock * knock * (0.4f + 0.6f * fast);
		const float vSpray = 0.18f * turn * contact * (0.7f + 0.6f * shake), vWind = (0.15f + 0.45f * windy * windy) * (0.55f + 0.9f * blow) * (1 - 0.8f * have[S::Rain]); // в шторм ветер ведёт Storm
		// Непогода звучит на открытом воздухе: мимо эха и фильтра трубы
		float weather[Block * 2] = {};
		storm.Generate(weather, n, have[S::Rain], tube, under, air);
		const float gRumble = G(110 + 190 * near_), gThunder = G(62), gCrash = G(520 + 420 * crack), gFoam = G(4200), gHiss = G(1300 + 210 * speed), gSlap = G(190 + 160 * shake);
		const float gSpray = G(2400), gWind = G(240 + 26 * air + 190 * blow);
		float vault[Block * 2] = {};
		barrel.Generate(vault, n, tube, size, speed * contact, under);
		// Труба глушит шум снаружи, её собственный голос ведёт Barrel; под водой остаётся только низ
		const float gFloor = G(34), gTone = G(std::max(240.f, 4800 * std::pow(0.3f, tube) * std::pow(0.07f, under))), wet = 0.05f * (1 - have[S::Rain]) * (1 - tube) + 0.1f * under;
		if (under > 0.5f && Uni() < dt * 14) {
			Bubble& b = bubbles[nextBubble++ % Voices];
			b = Bubble();
			b.t = 0; b.freq = 220 + 520 * Uni(); b.life = 0.05f + 0.09f * Uni(); b.pan = White() * 0.7f;
		}

		static constexpr int Delay[2][4] = {{1423, 1777, 2137, 2551}, {1493, 1693, 2239, 2437}};
		float top = 0, song[Block * 2] = {};
		music.Generate(song, n, have[S::Tune], under);
		for (int i = 0; i < n; i++) {
			float extra[2] = {}, bright = 0;
			for (Burst& b : bursts) {
				if (b.t > 2.6f) continue;
				b.t += 1 / rate;
				const float loud = std::min(1.f, b.t / 0.012f) * std::exp(-b.t * (4.2f / (0.6f + b.power))) * b.power;
				const float cut = std::min(0.9f, 3.14159f * (380 + 5200 * std::exp(-b.t * 5)) / rate);
				for (int c = 0; c < 2; c++) {
					b.f[c].Run(White(), cut, 1.2f);
					extra[c] += b.f[c].low * loud * 1.5f * (1 + (c ? b.pan : -b.pan));
				}
				// Глухой удар тела о воду
				const float thump = std::sin(Tau * (52 * b.t + 5 * (1 - std::exp(-b.t * 14)))) * std::exp(-b.t * 8) * b.power * 0.42f;
				extra[0] += thump; extra[1] += thump;
			}
			for (Bubble& b : bubbles) {
				if (b.t > b.life) continue;
				const float k = b.t / b.life;
				b.t += 1 / rate;
				b.phase += Tau * b.freq * (1 + 0.7f * k) / rate;
				const float x = std::sin(b.phase) * k * (1 - k) * (1 - k) * 1.1f * under;
				extra[0] += x * (1 - b.pan); extra[1] += x * (1 + b.pan);
			}
			for (Note& m : notes) {
				if (m.t > 0.7f) continue;
				m.t += 1 / rate;
				if (m.t < 0) continue;
				m.phase += Tau * m.freq / rate;
				bright += (std::sin(m.phase) + 0.22f * std::sin(m.phase * 3)) * std::min(1.f, m.t / 0.008f) * std::exp(-m.t * 7) * 0.11f;
			}
			for (int c = 0; c < 2; c++) {
				Side& s = sides[c];
				const float w = White(), w2 = White(), toward = 1 + (c ? pan : -pan) * 0.45f, drift = 1 + (c ? sway : -sway) * 0.7f;
				s.brown = (s.brown + 0.02f * w) / 1.02f;
				const float brown = s.brown * 3.4f;
				s.rumble.Run(brown, gRumble, 1.3f);
				s.thunder.Run(brown, gThunder, 0.8f);
				s.crash.Run(w2, gCrash, 1.6f);
				s.foam.Run(w, gFoam, 1.6f);
				s.hiss.Run(w2, gHiss, 1.5f);
				s.slap.Run(w, gSlap, 0.9f);
				s.spray.Run(w, gSpray, 1.3f);
				s.wind.Run(brown, gWind, 0.8f);
				const float x = s.rumble.low * vRumble + s.thunder.low * vThunder + (s.crash.band * vCrash + s.foam.band * vFoam) * toward
					+ s.hiss.band * vHiss + s.slap.band * vSlap + s.spray.high * vSpray * 0.5f + s.wind.band * vWind * drift + extra[c];
				s.floor.Run(x, gFloor, 1.4f); // бас ниже 34 Гц не слышен, только крадёт громкость
				s.tone.Run(s.floor.high, gTone, 1.4f);
				float echo = 0;
				for (int k = 0; k < 4; k++) {
					float& cell = s.comb[k][(ring + 4096 - Delay[c][k]) & 4095];
					s.damp[k] += (cell - s.damp[k]) * 0.45f;
					echo += s.damp[k];
					s.comb[k][ring & 4095] = s.tone.low + s.damp[k] * 0.74f;
				}
				// Мягкий ограничитель: громче единицы не бывает
				const float y = std::tanh(((s.tone.low + echo * 0.25f * wet) * Sea * (1 - 0.25f * have[S::Rain]) + weather[i * 2 + c] * 0.85f + vault[i * 2 + c] + bright * 0.7f) * master + song[i * 2 + c]);
				out[i * 2 + c] = y;
				top = std::max(top, std::abs(y));
			}
			ring = (ring + 1) & 4095;
		}
		if (top > peak.load(std::memory_order_relaxed)) peak.store(top, std::memory_order_relaxed);
	}
};

} // namespace crest
