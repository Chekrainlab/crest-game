#pragma once
// Брызги: веер с канта, шлейф, губа, перья с гребня, пенный вал, выдох трубы. Перенос src/render/spray.ts.
// Частица задаётся в момент рождения, место в полёте считается формулой с сопротивлением воздуха.
#include "Session.h"

namespace crest {

struct Particle { V3 pos, vel; float born = -100, life = 1, size = 0, cloud = 0, seed = 0, air = 0; };

class Spray {
public:
	static constexpr int Max = 12288;
	double density = 1;
	bool calm = false;
	std::vector<Particle> items = std::vector<Particle>(Max);

	void Clear() { for (Particle& p : items) p.born = -100; }

	void Burst(const V3& at, const V3& velocity, double time, int count, double power) {
		for (int i = 0; i < int(count * density); i++) {
			const double a = rnd() * 2 * Pi, r = rnd() * power;
			const bool cloud = i % 4 == 0;
			Emit(at + V3(rnd.Both(0.4), rnd() * 0.15, rnd.Both(0.4)), {velocity.x * 0.45 + std::cos(a) * r, 0.6 + rnd() * power * 1.15, velocity.z * 0.45 + std::sin(a) * r}, time, cloud ? 1.1 : 0.9, cloud ? 0.45 : 0.035 + rnd() * 0.04, cloud);
		}
	}

	void Step(WaveModel& model, double time, double dt, const Surfboard& board, double focusZ) {
		using namespace wave;
		const double H = model.params.height;
		const WaveState& st = model.state;
		if (board.airTime == 0 && board.wetted > 0.02 && board.waterSpeed > 3 && !board.loose) {
			const double roll = board.Roll(), hard = std::max(0.0, std::abs(roll) - 0.22) * std::min(2.2, board.load) * (board.waterSpeed / 8);
			for (carry += dt * density * (60 + 1300 * hard) * std::min(1.0, board.waterSpeed / 7); carry >= 1; carry--) {
				const double low = roll > 0 ? 1 : -1, out = 0.6 + hard * (2.6 + rnd() * 3.4);
				const WaveSample& w = model.Sample(board.position + board.right * (low * board.board.width * 0.4) - board.forward * (0.15 + rnd() * 0.65), time, s);
				const V3 v = board.velocity * 0.28 - board.right * (low * out) + board.up * (0.7 + hard * (1.4 + 2.6 * rnd())) + w.velocity * 0.5 + V3(rnd.Both(0.5), rnd.Both(0.4), rnd.Both(0.5));
				const bool cloud = rnd() < 0.16 && hard > 0.25;
				Emit(w.point, v, time, cloud ? 0.8 : 0.55 + rnd() * 0.5, cloud ? 0.3 : 0.018 + rnd() * 0.032, cloud);
			}
		}
		if (board.airTime < 0.12 && board.waterSpeed > 4.5 && !board.loose) {
			const double fast = std::min(1.6, (board.waterSpeed - 4.5) / 6), turn = std::min(1.0, std::abs(board.Roll()) * board.load);
			for (plume += dt * density * fast * (260 + 480 * turn); plume >= 1; plume--) {
				const WaveSample& w = model.Sample(board.position - board.forward * (0.75 + rnd() * 0.5), time, s);
				const double away = board.Roll() > 0 ? -1 : 1, big = 1 + 0.35 * fast * std::min(1.5, H / 6), up = (0.5 + rnd() * rnd() * (2.2 + 4.2 * turn)) * big;
				const V3 v = board.velocity * 0.12 + board.right * (away * (0.3 + 2.6 * turn * rnd()) + rnd.Both(0.5)) + w.normal * up + V3(w.velocity.x * 0.4, w.velocity.y * 0.3, w.velocity.z * 0.4);
				// Больше капель, чем пыли: сплошные клубы за доской похожи на дым
				const bool cloud = rnd() < 0.3;
				Emit(w.point + V3(rnd.Both(0.12), 0.05, rnd.Both(0.12)), cloud ? v * 0.8 : v * (1 + 0.5 * rnd()), time, cloud ? 0.35 + rnd() * 0.7 : 0.5 + rnd() * 0.6, cloud ? (0.10 + rnd() * 0.22) * big : 0.008 + rnd() * rnd() * 0.022, cloud);
			}
		}
		if (st.reach < 0 || st.height < 0.3) return;
		const double side = focusZ >= 0 ? 1 : -1, front = model.PeelZ(side), root = std::sqrt(H);
		for (lip += dt * density * (130 + 70 * H); lip >= 1; lip--) {
			const double pick = rnd();
			if (pick < 0.3) {
				const bool mist = !calm && rnd() < 0.35;
				const WaveSample& w = model.SurfaceAt(mist ? UCrest + rnd() * 1.5 : UTip - 0.6 + rnd(), front - side * H * (rnd() * 5 - 1.6), time, s);
				if (w.stage < 2.05) continue;
				Emit(w.point, w.velocity + V3(rnd.Both(0.5), rnd() * 0.9, rnd.Both(0.4)), time, mist ? 1.3 : 0.8, mist ? 0.22 * root : 0.02 + rnd() * 0.035, mist);
			} else if (pick < 0.62) {
				const WaveSample& w = model.SurfaceAt(UFoot - 0.4 + rnd() * 1.2, front - side * H * (0.6 + rnd() * 4.4), time, s);
				if (w.stage < 2.9) continue;
				const double kick = root * (0.6 + std::min(1.0, w.stage - 2.7));
				const bool cloud = rnd() < 0.55;
				Emit(w.point, {st.speed * 0.75 + rnd.Both(1) + kick, kick * (0.8 + 1.7 * rnd()), rnd.Both(1.2)}, time, cloud ? 1.2 : 0.8, cloud ? 0.34 * root : 0.03 + rnd() * 0.05, cloud);
			} else {
				const WaveSample& w = model.SurfaceAt(UCrest + rnd() * 7.5, front - side * H * (4.5 + std::pow(rnd(), 1.6) * 16), time, s);
				if (w.stage < 3.4) continue;
				Emit(w.point - V3(0, 0.1, 0), {w.velocity.x * 0.9 + rnd.Both(1.2) + 0.8, 0.8 + rnd() * 1.7 * root, rnd.Both(1.2)}, time, 1.1 + rnd() * 0.5, (0.3 + rnd() * 0.3) * root, true);
			}
		}
		// Ветер срывает с кромки водяную пыль: перья отстают от волны и густеют там, где гребень вот-вот рухнет
		if (!calm) for (feather += dt * density * 9000; feather >= 1; feather--) {
			const double z = focusZ + side * (-85 + rnd() * 130);
			const WaveSample& w = model.SurfaceAt(UCrest - 0.2 + rnd() * 1.5, z, time, s);
			const double gust = std::max(0.0, std::sin(z * 0.61) * 0.5 + std::sin(z * 0.23 + 1 + time * 0.7) * 0.5 + 0.45 + 0.5 * Smooth(1.2, 2, w.stage)) * Smooth(0.7, 1.35, w.stage) * (1 - Smooth(3.4, 4.2, w.stage));
			if (rnd() > gust) continue;
			const double wild = Smooth(1, 2.2, w.stage), throwUp = (0.8 + 6.5 * rnd() * rnd() + 1.2 * rnd()) * (0.55 + 0.22 * root * (0.5 + wild));
			const bool cloud = rnd() < 0.6;
			const V3 v(st.speed * (cloud ? 1.0 + 0.45 * rnd() : 0.95 + 0.3 * rnd()), throwUp * (cloud ? 1.5 : 1), rnd.Both(0.6 + wild));
			Emit(w.point + V3(0, 0.05, 0), v, time, cloud ? 0.7 + (0.8 + wild) * rnd() : 0.5 + 0.7 * rnd(), cloud ? (0.26 + 0.5 * rnd()) * (1 + 0.9 * wild) : 0.010 + 0.026 * rnd() * rnd(), cloud, st.speed * (0.62 + 0.3 * rnd())); // воздух у гребня едет вместе с волной
		}
		spit -= dt;
		if (spit < 0 && H > 1.8) {
			spit = 4 + rnd() * 4;
			for (int i = 0; i < int(150 * density); i++) {
				const bool cloud = !calm && i % 3 > 0;
				Emit({st.crestX + H * (0.75 + rnd.Both(0.3)), H * (0.35 + rnd.Both(0.22)), front - side * H * (1.2 + rnd() * 1.6)}, {st.speed + rnd.Both(1.2), rnd.Both(1) + 0.6, side * (model.params.peelSpeed + 5 + rnd() * 7)}, time, 1.2 + rnd() * 0.5, cloud ? 0.34 * root : 0.03, cloud);
			}
		}
	}

	/** Место, размер и прозрачность частицы; false — её уже нет */
	static bool At(const Particle& p, double time, double wind, V3& pos, double& size, double& alpha, double& k) {
		const double t = time - p.born;
		k = t / p.life;
		if (t < 0 || k >= 1) return false;
		const double drag = 0.7 + 1.9 * p.cloud, fall = Mix(9.81, 2, p.cloud), e = (1 - std::exp(-drag * t)) / drag, w = p.air - wind * 0.55;
		pos = {p.pos.x + (p.vel.x - w) * e + w * t, p.pos.y + p.vel.y * e - fall * (t - e) / drag, p.pos.z + p.vel.z * e};
		size = p.size * (p.cloud > 0 ? 1 + 2.6 * std::sqrt(k) : 1);
		alpha = Mix(0.8, 0.42, p.cloud) * (1 - k * k) * Smooth(0, 0.04, t);
		return true;
	}

private:
	WaveSample s;
	Random rnd;
	int next = 0;
	double carry = 0, plume = 0, lip = 0, feather = 0, spit = 3;

	void Emit(const V3& p, const V3& v, double time, double life, double size, bool cloud, double air = 0) {
		Particle& i = items[next];
		i.pos = p; i.vel = v; i.born = float(time); i.life = float(life); i.size = float(size); i.cloud = cloud ? 1.f : 0.f; i.seed = float(rnd()); i.air = float(air);
		next = (next + 1) % Max;
	}
};

} // namespace crest
