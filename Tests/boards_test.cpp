// Три доски в настоящих заездах: как едут, падают ли, чем отличаются. Запуск: Tests/run.sh boards
#include "../Source/CrestUnreal/Sim/Tricks.h"
#include <cstdio>
#include <iterator>
using namespace crest;

int main() {
	static const char* Names[] = {"короткая", "рыба", "лонгборд"};
	const double dt = 1.0 / 120;
	int bad = 0;
	for (int kind = 0; kind < 3; kind++) {
		double all = 0, points = 0, top = 0, mean = 0, tube = 0, turn = 0, planing = 0, flat = 0; int rides = 0, stood = 0, falls = 0, ends[16] = {};
		for (double wind : {3.0, 9.0}) for (double H : {6.0, 7.5, 9.0}) for (double side : {1.0, -1.0}) for (int style = 0; style < 4; style++) {
			WaveParams wp = WaveParams::Giant(H); wp.wind = wind; WaveModel w(wp); Surfboard b; b.SetBoard(BoardParams::Of(kind)); Session s(w, b); DemoRider demo; TrickDetector find; Score score; Commands c; WaveSample at;
			double t = s.Start(side), key = 0, ready = 0;
			b.tuning.assist = 0.5;
			if (style == 3) demo.ahead = -0.4;
			for (int i = 0; i < 120 * 60 && s.phase != Phase::Done; i++) {
				if (style == 0 || style == 3) demo.Drive(dt, b, w, s, c);
				else {
					if (s.canStand) ready += dt;
					const double h = s.heightOnWave + b.velocity.y * 0.15 / H;
					if (h > (style == 1 ? 0.62 : 0.8)) key = -side; else if (h < (style == 1 ? 0.25 : 0.15)) key = side;
					if (s.phase != Phase::Ride) key = 0;
					c.lean += (key - c.lean) * (1 - std::exp(-dt / 0.04));
					c.trim = c.crouch = 0; c.action = s.phase == Phase::Paddle; c.pressed = ready > 0.15;
				}
				w.SetTime(t); s.Control(c); b.Step(w, t, dt); t += dt; s.Update(t, dt);
				if (s.phase == Phase::Ride) { score.Ride(dt, b.velocity.Len(), s.gap, H, s.inTube); mean += b.velocity.Len() * dt; turn = std::max(turn, b.airTime > 0 ? 0 : std::abs(Dot(b.omega, b.surfaceNormal))); }
				w.Sample(b.position, t, at);
				for (const auto& f : find.Update(dt, b, s, at.u)) score.Add(f.id, f.quality);
			}
			score.Close(); rides++; stood += s.rideTime > 0.5; all += s.rideTime; points += score.total; top = std::max(top, score.topSpeed); tube += score.tubeTime; ends[int(s.reason)]++;
			falls += s.reason == EndReason::Nose || s.reason == EndReason::Balance || s.reason == EndReason::Impact || s.reason == EndReason::Lip;
			if (b.faults || !std::isfinite(score.total)) bad++;
		}
		// Насколько быстро доска разворачивается и как держит ход на ровной воде
		{
			WaveParams wp = WaveParams::Giant(6); wp.wind = 3; WaveModel w(wp); Surfboard b; b.SetBoard(BoardParams::Of(kind)); Session s(w, b); double t = s.Start(1); WaveSample at;
			const WaveSample& far = w.Sample(V3(b.position.x + 90, 0, b.position.z), t, at);
			b.Place(far.point, V3(0, 1, 0), V3(1, 0, 0), V3(12, 0, 0)); b.stance = 1; b.tuning.assist = 0.5;
			const V3 from = b.velocity; const double z = b.position.x;
			for (int i = 0; i < 120 * 2; i++) { w.SetTime(t); b.Step(w, t, dt); t += dt; }
			flat = b.velocity.Len() / from.Len(); planing = b.position.x - z;
		}
		printf("%-9s встал %d/%d, на ногах %.1f с, средняя %.1f м/с, до %.0f км/ч, очки %.0f, труба %.1f с, падений %d | накат 2 с: %.0f м, осталось %.0f%% хода | причины", Names[kind], stood, rides, all / rides, mean / all, top * 3.6, points / rides, tube, falls, planing, flat * 100);
		for (int i = 0; i < 16; i++) if (ends[i]) printf(" %d:%d", i, ends[i]);
		printf("\n");
		if (stood < rides * 0.95) bad++;
	}
	printf("%s\n", bad ? "FAIL" : "OK");
	return bad != 0;
}
