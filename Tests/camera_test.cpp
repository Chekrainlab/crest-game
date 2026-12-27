// Камера без движка: не в воде ли она, виден ли сёрфер и целиком ли он в кадре. Запуск: Tests/run.sh camera [log]
#include "../Source/CrestUnreal/Sim/Camera.h"
#include <cstdio>
using namespace crest;

int main(int argc, char**) {
	const bool log = argc > 2;
	const double dt = 1.0 / 120;
	double away = 0, biggest = 0;
	int nearby = 0;
	int total[2] = {}, wet[2] = {}, hidden[2] = {}, cut[2] = {}, jumps = 0, longest = 0, drowned = 0;
	for (double wind : {3.0, 9.0}) for (double H : {6.0, 9.0}) for (double side : {1.0, -1.0}) for (int style = 0; style < 4; style++) {
		WaveParams wp = WaveParams::Giant(H); wp.wind = wind;
		WaveModel w(wp); Surfboard b; Session s(w, b); DemoRider demo; Commands c; ChaseCamera cam; WaveSample at;
		double t = s.Start(side), key = 0, ready = 0;
		b.tuning.assist = 0.5;
		if (style == 3) demo.ahead = -0.4;
		V3 last, move;
		int n[2] = {}, a[2] = {}, h[2] = {}, k[2] = {}, j = 0, run = 0, worst = 0;
		for (int i = 0; i < 120 * 40 && s.phase != Phase::Fall && s.phase != Phase::Done; i++) {
			if (style == 0 || style == 3) demo.Drive(dt, b, w, s, c);
			else {
				if (s.canStand) ready += dt;
				const double y = s.heightOnWave + b.velocity.y * 0.15 / H;
				if (y > (style == 1 ? 0.62 : 0.8)) key = -side; else if (y < (style == 1 ? 0.25 : 0.15)) key = side;
				if (s.phase != Phase::Ride) key = 0;
				c.lean += (key - c.lean) * (1 - std::exp(-dt / 0.04));
				c.trim = 0; c.action = s.phase == Phase::Paddle; c.pressed = ready > 0.15;
			}
			w.SetTime(t); s.Control(c); b.Step(w, t, dt); t += dt; s.Update(t, dt);
			if (i % 2) continue;
			cam.Update(2 * dt, b.position, b.velocity, s, w, t);
			w.SetTime(t);
			if (s.phase != Phase::Ride) { last = cam.eye - b.position; move = V3(); continue; }
			const int in = s.tubeBlend > 0.3;
			const V3 view = (cam.aim - cam.eye).Unit(), right = Cross(view, V3(0, 1, 0)).Unit(), up = Cross(right, view), chest = b.position + (s.head - b.position) * 0.6;
			const double tan = std::tan(cam.fov * Pi / 360), depth = w.Sample(cam.eye, t, at).distance;
			if (w.Sample(chest, t, at).distance < 0.05) { drowned++; last = cam.eye - b.position; continue; } // губа накрыла самого сёрфера
			bool blocked = false;
			for (int q = 1; q < 14; q++) if (w.Sample(cam.eye + (chest - cam.eye) * (q / 15.0), t, at).distance < 0) blocked = true;
			bool out = false;
			double feet = 0;
			for (const V3& p : {b.position - V3(0, 0.1, 0), s.head + V3(0, 0.1, 0)}) {
				const V3 d = p - cam.eye;
				const double far_ = Dot(d, view), y = Dot(d, up) / (far_ * tan), x = Dot(d, right) / (far_ * tan * 16 / 9);
				if (feet == 0) feet = y;
				if (far_ < 0.3 || std::abs(y) > 0.94 || std::abs(x) > 0.94) out = true;
			}
			const V3 now = cam.eye - b.position, step = now - last;
			const bool jump = (step - move).Len() > 0.35;
			if (jump && log) printf("   рывок %.2f м: ветер %.0f H=%.0f %+.0f стиль %d, %.2f с, труба %.2f, отход %.1f -> %.1f, просвет губы %.2f\n", (step - move).Len(), wind, H, side, style, s.rideTime, s.tubeBlend, last.Len(), now.Len(), s.gap / H);
			if (!in) { away += now.Len(); if (now.Len() < 7) nearby++; }
			biggest = std::max(biggest, (step - move).Len());
			move = step; last = now;
			n[in]++; a[in] += depth < 0.05; h[in] += blocked; k[in] += out; j += jump;
			run = (depth < 0.05 || blocked) ? run + 1 : 0; worst = std::max(worst, run);
			if (log && in && i % 8 == 0) printf("   %5.2f труба %.2f стадия %.2f вода %5.2f закрыт %d сёрфер в воде %.2f ноги %5.2f отход (%.1f %.1f %.1f)%s\n", s.rideTime, s.tubeBlend, s.stage, depth, blocked, w.Sample(chest, t, at).distance, feet, now.x, now.y, now.z, jump ? " РЫВОК" : "");
		}
		for (int q = 0; q < 2; q++) { total[q] += n[q]; wet[q] += a[q]; hidden[q] += h[q]; cut[q] += k[q]; }
		jumps += j; longest = std::max(longest, worst);
		if (n[1]) printf("ветер %.0f H=%.0f %+.0f стиль %d: в трубе %.1f с | в воде %d закрыт %d обрезан %d из %d | рывков %d, хуже всего %.2f с подряд\n", wind, H, side, style, n[1] / 60.0, a[1], h[1], k[1], n[1], j, worst / 60.0);
	}
	const char* Names[2] = {"вне трубы", "в трубе"};
	for (int q = 0; q < 2; q++) printf("%s: кадров %d, в воде %.1f%%, закрыт %.1f%%, обрезан %.1f%%\n", Names[q], total[q], 100.0 * wet[q] / total[q], 100.0 * hidden[q] / total[q], 100.0 * cut[q] / total[q]);
	printf("вне трубы камера в среднем в %.1f м, ближе 7 м %.1f%% времени; самый сильный рывок %.2f м\n", away / total[0], 100.0 * nearby / total[0], biggest);
	const bool ok = wet[1] < 0.01 * total[1] && hidden[1] < 0.04 * total[1] && cut[1] < 0.02 * total[1];
	printf("сёрфера накрыло: %d кадров, рывков %d, дольше всего не видно %.2f с\n%s\n", drowned, jumps, longest / 60.0, ok ? "OK" : "FAIL");
	return ok ? 0 : 1;
}
