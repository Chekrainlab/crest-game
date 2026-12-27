// Сверка физики Unreal-версии с браузерной по Tests/fixture.txt. Запуск: Tests/run.sh
#define _CRT_SECURE_NO_WARNINGS
#include "../Source/CrestUnreal/Sim/Body.h"
#include "../Source/CrestUnreal/Sim/Camera.h"
#include "../Source/CrestUnreal/Sim/Spray.h"
#include <cstdio>
#include <chrono>
using namespace crest;

int main(int argc, char** argv) {
	FILE* f = fopen(argc > 1 ? argv[1] : "fixture.txt", "r");
	if (!f) { puts("no fixture"); return 2; }
	double worst[4] = {0, 0, 0, 0}; // точка, нормаль, скорость, стадия
	int samples = 0, rides = 0, bad = 0, steps = 0, phaseMiss = 0;
	double posErr = 0, rotErr = 0;
	WaveModel wave(WaveParams::Giant(9)), rideWave(WaveParams::Giant(9));
	Surfboard board; Session session(rideWave, board); DemoRider demo;
	double t = 0, H = 0, mode = 0, waveMs = 0;
	Commands c;
	char kind[4];
	while (fscanf(f, "%3s", kind) == 1) {
		double v[17];
		const int n = kind[0] == 'W' ? 16 : kind[0] == 'R' ? 4 : 15;
		for (int i = 0; i < n; i++) if (fscanf(f, "%lf", &v[i]) != 1) { puts("bad fixture"); return 2; }
		if (kind[0] == 'W') {
			if (wave.params.height != v[0]) wave.SetParams(WaveParams::Giant(v[0]));
			WaveSample s;
			const auto a = std::chrono::steady_clock::now();
			wave.Sample({v[2], v[3], v[4]}, v[1], s);
			waveMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
			const double e[4] = {(s.point - V3(v[5], v[6], v[7])).Len(), (s.normal - V3(v[8], v[9], v[10])).Len(), (s.velocity - V3(v[11], v[12], v[13])).Len(), std::abs(s.stage - v[15])};
			for (int i = 0; i < 4; i++) worst[i] = std::max(worst[i], e[i]);
			if (e[0] > 1e-6 || e[1] > 1e-5 || e[2] > 1e-4) bad++;
			samples++;
		} else if (kind[0] == 'R') {
			if (rides) printf("  end pos err %.2e m, rot err %.2e\n", posErr, rotErr);
			H = v[0]; mode = v[2];
			rideWave.SetParams(WaveParams::Giant(H));
			board = Surfboard();
			t = session.Start(v[1]);
			demo.Reset(); c = Commands();
			posErr = rotErr = 0;
			printf("ride H=%g side=%g %s start err %.1e\n", H, v[1], mode ? "keys" : "demo", std::abs(t - v[3]));
			rides++;
		} else {
			rideWave.SetTime(t);
			if (mode == 0) { // автопилот считает команды сам и должен получить те же
				demo.Drive(1.0 / 120, board, rideWave, session, c);
			} else { c.lean = v[0]; c.trim = v[1]; c.action = v[2] != 0; c.crouch = v[3] != 0; c.pressed = v[4] != 0; }
			session.Control(c);
			board.Step(rideWave, t, 1.0 / 120);
			t += 1.0 / 120;
			session.Update(t, 1.0 / 120);
			posErr = std::max(posErr, (board.position - V3(v[5], v[6], v[7])).Len());
			const Quat& q = board.orientation;
			rotErr = std::max(rotErr, 1 - std::abs(q.x * v[8] + q.y * v[9] + q.z * v[10] + q.w * v[11]));
			if (int(session.phase) != int(v[13])) phaseMiss++;
			if (posErr > 0.01) bad++;
			steps++;
		}
	}
	printf("  end pos err %.2e m, rot err %.2e\n", posErr, rotErr);
	printf("wave samples %d: worst point %.2e m, normal %.2e, velocity %.2e m/s, stage %.2e; %.2f us each\n", samples, worst[0], worst[1], worst[2], worst[3], waveMs * 1000 / samples);
	printf("rides %d, steps %d, phase mismatches %d, bad %d, faults %d\n%s\n", rides, steps, phaseMiss, bad, board.faults, bad || phaseMiss ? "FAIL" : "OK");
	return bad || phaseMiss ? 1 : 0;
}
