// Трюки, очки и уроки в настоящих заездах без Unreal. Запуск: Tests/run.sh tricks
#include "../Source/CrestUnreal/Sim/Tricks.h"
#include <cstdio>
using namespace crest;
static const char* Names[] = {"bottom", "cutback", "lip", "floater", "tube", "air", "air180", "air360"};

int main() {
	int bad = 0, kinds[8] = {};
	const double dt = 1.0 / 120;
	for (double wind : {3.0, 9.0}) for (double H : {6.0, 7.5, 9.0}) for (double side : {1.0, -1.0}) for (int style = 0; style < 4; style++) {
		WaveParams wp = WaveParams::Giant(H); wp.wind = wind; WaveModel w(wp); Surfboard b; Session s(w, b); DemoRider demo; TrickDetector find; Score score; Tutor tutor; Commands c; WaveSample at;
		double t = s.Start(side), key = 0, ready = 0, sum = 0;
		b.tuning.assist = 0.5;
		if (style == 3) demo.ahead = -0.4; // держится у обрушения, чтобы попасть в трубу
		char log[2000] = ""; int n = 0;
		for (int i = 0; i < 120 * 60 && s.phase != Phase::Done; i++) {
			if (style == 0 || style == 3) demo.Drive(dt, b, w, s, c);
			else { // клавиши: вверх-вниз по стенке, style 2 — размашистее
				if (s.canStand) ready += dt;
				const double h = s.heightOnWave + b.velocity.y * 0.15 / H;
				if (h > (style == 1 ? 0.62 : 0.8)) key = -side; else if (h < (style == 1 ? 0.25 : 0.15)) key = side;
				if (s.phase != Phase::Ride) key = 0;
				c.lean += (key - c.lean) * (1 - std::exp(-dt / 0.04));
				c.trim = 0; c.crouch = tutor.lesson == Lesson::Crouch;
				c.action = s.phase == Phase::Paddle || (tutor.lesson == Lesson::Pump && std::fmod(s.rideTime, 0.8) < 0.4);
				c.pressed = ready > 0.15;
			}
			w.SetTime(t); s.Control(c); b.Step(w, t, dt); t += dt; s.Update(t, dt);
			tutor.Update(dt, s, c);
			if (s.phase == Phase::Ride || s.phase == Phase::Popup) score.Ride(dt, b.velocity.Len(), s.gap, H, s.inTube);
			w.Sample(b.position, t, at);
			for (const auto& f : find.Update(dt, b, s, at.u)) {
				const double p = score.Add(f.id, f.quality); sum += p; kinds[int(f.id)]++;
				if (!(p >= 0) || !std::isfinite(p) || f.quality <= 0) bad++;
				if (n < 1900) n += snprintf(log + n, 2000 - n, " %.1fs %s+%.0f", s.rideTime, Names[int(f.id)], p);
			}
		}
		score.Close();
		if (!std::isfinite(score.total) || score.total + 1e-6 < sum) bad++;
		if (style == 1 && tutor.lesson != Lesson::Done) { printf("  урок остановился на %d\n", int(tutor.lesson)); }
		printf("ветер %.0f H=%.1f %+.0f style %d: %.1f s, end %d, %.0f очков, труба %.1f с, до %.0f км/ч, урок %d |%s\n", wind, H, side, style, s.rideTime, int(s.reason), score.total, score.tubeTime, score.topSpeed * 3.6, int(tutor.lesson), log);
	}
	for (int i = 0; i < 8; i++) printf("%s %d  ", Names[i], kinds[i]);
	printf("\n%s\n", bad ? "FAIL" : "OK");
	return bad;
}
