// Проверка звука без движка: проигрывает заезд с падением, пишет ride.wav. Запуск: Tests/sound.sh
#include "../Source/CrestUnreal/Sim/Sound.h"
#include <chrono>
#include <cstdio>
using namespace crest;

int main(int count, char** argv) {
	const bool storm = count > 2 && (argv[2][0] == 't' || argv[2][0] == 'w'); // t — шторм, w — шторм без музыки
	const bool sea = count < 3 || argv[2][0] != 'm', tune = count < 3 || argv[2][0] != 's' && argv[2][0] != 'w' && argv[2][0] != 'b';
	const bool barrel = count > 2 && (argv[2][0] == 'b' || argv[2][0] == 'c'); // b — труба с 10-й по 14-ю секунду без музыки, c — с музыкой
	WaveModel wave{WaveParams::Giant(9)};
	Surfboard board;
	Session session{wave, board};
	auto synth = std::make_unique<Synth>();
	synth->Start(48000);
	double t = session.Start(1), key = 0, ready = 0, lean = 0, under = 0, work = 0;
	bool could = false, fell = false;
	std::vector<float> all;
	const double step = 1.0 / 120, begin = t;
	for (int i = 0; i < 120 * (barrel ? 20 : sea ? 40 : 100); i++) {
		wave.SetTime(t);
		if (session.canStand) ready += step;
		const double h = session.heightOnWave + board.velocity.y * 0.15 / 9;
		if (h > 0.62) key = -1; else if (h < 0.25) key = 1;
		if (session.phase != Phase::Ride) key = 0;
		lean += (key - lean) * (1 - std::exp(-step / 0.04));
		Commands c; c.lean = lean; c.action = session.phase == Phase::Paddle; c.pressed = ready > 0.15;
		session.Control(c);
		board.Step(wave, t, step);
		t += step;
		session.Update(t, step);
		if (session.phase == Phase::Ride && session.rideTime > (barrel ? 60 : 15)) session.Fall(EndReason::Balance);
		if (session.canStand && !could) synth->Chime(0);
		could = session.canStand;
		if (session.phase == Phase::Fall && !fell) { fell = true; synth->Splash(1.3); printf("fall %.2f\n", t - begin); }
		if (fell) under += step;
		Soundscape now = Synth::Hear(session, board, 9, fell && under > 0.4 && under < 2.6 ? 0.6 : -1, 0.8, sea, tune);
		now.v[Soundscape::Rain] = storm; if (barrel) now.v[Soundscape::Tube] = float(Smooth(10, 10.6, t - begin) * (1 - Smooth(14, 14.4, t - begin))); synth->Set(now);
		if (storm && i % 960 == 480) synth->Thunder(i % 1920 == 480 ? 0.9 : 0.4);
		if (i % 480 == 0) printf("t %.0f phase %d speed %.1f gap %.0f stage %.2f load %.1f roll %.2f\n", t - begin, int(session.phase), board.waterSpeed, session.gap, session.stage, board.load, board.Roll());
		float buffer[800];
		const auto a = std::chrono::steady_clock::now();
		synth->Generate(buffer, 400);
		work += std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
		all.insert(all.end(), buffer, buffer + 800);
		if (fell && under > 5 && count < 3) break;
	}
	int bad = 0; float peak = 0;
	for (float x : all) { if (!(std::abs(x) <= 1)) bad++; peak = std::max(peak, std::abs(x)); }
	FILE* f = nullptr; fopen_s(&f, argv[1], "wb");
	const uint32_t bytes = uint32_t(all.size() * 2), riff = 36 + bytes, sixteen = 16, sr = 48000, bps = 192000; const uint16_t fmt = 1, ch = 2, align = 4, bits = 16;
	fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sixteen, 4, 1, f); fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&bps, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
	for (float x : all) { const int16_t v = int16_t(x * 32000); fwrite(&v, 2, 1, f); }
	fclose(f);
	const double seconds = all.size() / 96000.0;
	printf("%.1f s, peak %.2f, bad %d, cost %.2f%% of one core\n", seconds, peak, bad, work / seconds * 100);
	return bad ? 1 : 0;
}
