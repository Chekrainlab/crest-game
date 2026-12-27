// Непогода по частям, без моря и музыки: storm_rain.wav, storm_wind.wav, storm_thunder.wav, storm_all.wav. Запуск: Tests/run.sh storm
#include "../Source/CrestUnreal/Sim/Storm.h"
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
using namespace crest;

static double Db(double v) { return 20 * std::log10(v + 1e-9); }

int main() {
	const char* Names[4] = {"rain", "wind", "thunder", "all"};
	int bad = 0;
	for (int k = 0; k < 4; k++) {
		auto s = std::make_unique<Storm>();
		s->Start(48000);
		const float keep[3] = {s->rainLevel, s->windLevel, s->thunderLevel};
		s->rainLevel = k == 0 || k == 3 ? keep[0] : 0; s->windLevel = k == 1 || k == 3 ? keep[1] : 0; s->thunderLevel = k >= 2 ? keep[2] : 0;
		std::vector<float> all(48000 * 36 * 2);
		for (size_t i = 0; i + 64 <= all.size(); i += 64) {
			if (i == 96000 * 2) s->Strike(0.9f);
			if (i == 96000 * 14) s->Strike(0.4f);
			if (i == 96000 * 25) s->Strike(0.65f);
			s->Generate(&all[i], 32, 1, 0, 0, 18);
		}
		std::vector<double> loud;
		double top = 0;
		for (size_t w = 0; w + 19200 <= all.size(); w += 19200) { double e = 0; for (int i = 0; i < 19200; i++) { const float x = all[w + i]; if (!(std::abs(x) < 1.5)) bad++; e += x * x; top = std::max(top, double(std::abs(x))); } loud.push_back(std::sqrt(e / 19200)); }
		std::sort(loud.begin(), loud.end());
		printf("%-8s тихо %.1f, обычно %.1f, громко %.1f дБ, пик %.2f\n", Names[k], Db(loud[loud.size() / 10]), Db(loud[loud.size() / 2]), Db(loud[loud.size() * 95 / 100]), top);
		FILE* f = nullptr;
		fopen_s(&f, ("../Intermediate/SimTest/storm_" + std::string(Names[k]) + ".wav").c_str(), "wb");
		if (!f) return 2;
		const uint32_t bytes = uint32_t(all.size() * 2), h[] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, bytes};
		fwrite(h, 4, 11, f);
		for (float x : all) { const int16_t v = int16_t(std::max(-1.f, std::min(1.f, x)) * 32000); fwrite(&v, 2, 1, f); }
		fclose(f);
	}
	printf("%s\n", bad ? "FAIL" : "OK");
	return bad != 0;
}
