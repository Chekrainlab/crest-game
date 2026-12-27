#pragma once
// Камера сзади и со стороны берега: пружина, запрет заходить в воду, поворот мышью. Перенос src/core/chaseCamera.ts.
#include "Session.h"

namespace crest {

namespace chase {
constexpr double Back = 6, Shore = 3, Height = 3, NearBack = 4.4, NearShore = 1.9, NearHeight = 1.1, TubeBack = 4.2, TubeShore = 0.15, TubeHeight = 0.62, Stiffness = 6.5, Look = 3.2, Clearance = 0.35, Shake = 0.05;
constexpr double SpeedSlow = 5, SpeedFast = 13;
/** Вертикальный угол обзора в покое и на скорости, градусы */
constexpr double FovSlow = 44, FovFast = 54;
/** На больших волнах камера стоит у подошвы со стороны берега и смотрит на стенку: отход, вынос к берегу, высота над водой */
constexpr double BigBack = 11, BigShore = 10, BigHeight = 2.6, BigFollow = 0.45;
}
namespace orbit {
constexpr double Pivot = 0.9, Low = -0.12, High = 1.3, Near = 1.3, Margin = 0.4, Climb = 0.15, Enough = 0.75, ClimbTime = 0.18, Release = 0.35;
constexpr int Steps = 12, Climbs = 8;
}

class ChaseCamera {
public:
	V3 eye, aim;
	double fov = chase::FovSlow;
	/** Отход камеры: 1 — далеко, меньше — ближе; в трубе не действует */
	double zoom = 1;

	void Reset() { fresh = true; inside = false; tube = close = 0; boom = outer = 1; boomRate = 0; Straighten(); }
	/** Мышь вправо — взгляд вправо, мышь вниз — взгляд вниз */
	void Turn(double dx, double dy) { yaw -= dx; pitch = Clamp(pitch + dy, orbit::Low - orbit::High, orbit::High - orbit::Low); }
	double Yaw() const { return yaw; }
	void Straighten() { yaw = pitch = climb = 0; reach = 1; }

	void Update(double dt, const V3& target, const V3& velocity, const Session& session, WaveModel& model, double time) {
		using namespace chase;
		const double H = model.params.height, side = session.side;
		auto ease = [&](double tau) { return fresh ? 1.0 : 1 - std::exp(-dt / tau); };
		tube += (session.tubeBlend - tube) * ease(0.35);
		const double t = tube, big = 1 + std::max(0.0, H - 2) * 0.22, speed = std::hypot(velocity.x, velocity.z);
		const bool riding = session.phase == Phase::Ride || session.phase == Phase::Popup, down = session.phase == Phase::Fall || session.phase == Phase::Done;
		const double grand = Smooth(3.5, 6, H) * (riding ? 1 : 0);
		V3 want(Mix(riding ? 0.12 : -0.35, -0.22, grand), 0, side);
		if (riding && speed > 1) want += velocity * (Mix(0.45, 0.12, grand) * (1 - t) / speed);
		dir = Mix(dir, want.Unit(), ease(0.35));
		dir.y = 0;
		dir = dir.Unit();

		close += (Clamp(2.4 - session.gap / H, 0, 1) * (riding ? 1 : 0) - close) * ease(0.3);
		const double wide = (1 + (big - 1) * (1 - t)) * Mix(zoom, 1, t);
		const double back = Mix(Mix(Back, NearBack, close), TubeBack, t) * wide, shore = Mix(Mix(Shore, NearShore, close), TubeShore, t) * wide;
		const double height = Mix(Mix(Height, NearHeight, close), TubeHeight, t) * (1 + (big - 1) * 0.6 * (1 - t));
		want = dir * -back + V3(shore, height, 0);
		if (grand > 0 && !down) {
			const double scale = H / 9 * zoom;
			const V3 low = dir * (-BigBack * scale) + V3(BigShore * scale, BigHeight - (1 - BigFollow) * target.y, 0);
			want = Mix(want, low, grand * (1 - t));
		}
		inside = !down && (inside ? t > 0.35 : t > 0.6);
		if (inside) {
			double z = target.z - side * back;
			for (int i = 0; i < 6 && model.StageAt(z) > 3.3; i++) z += side * back * 0.12;
			V3 mid;
			const int from = int(wave::UTip), to = int(wave::UFoot);
			for (int u = from; u < to; u++) mid += model.SurfaceAt(u + 0.5, z, time, sample).point / (to - from);
			// Держимся за спиной и невысоко: над головой доска уходила бы из кадра
			want = V3(target.x + Clamp(mid.x + 0.12 * H - target.x, -1.0, 1.8), std::max(0.45, Clamp(mid.y * 0.9, target.y + 0.9, target.y + 1.7)), z) - target;
		} else if (down) want += V3(2 + 0.5 * H, 0.9 + 0.2 * H, 0);
		else want.x = std::max(want.x, std::min(LipX(model, target.z + want.z, target.y + 0.3, time) + 1.1 - target.x, want.x + 2.6 * H));

		if (fresh) { offset = want; rate = V3(); }
		const double w = Stiffness, h = std::min(dt, 0.05), k = 1 / ((1 + w * h) * (1 + w * h));
		rate = (rate - (offset - want) * (w * w * h)) * k;
		offset += rate * h;
		eye = target + offset;
		outer += ((inside ? 0 : 1) - outer) * ease(inside ? 0.05 : 0.5); // из трубы выезжаем плавно
		if (!inside && !down) eye.x += (std::max(eye.x, std::min(LipX(model, eye.z, target.y + 0.3, time) + 0.5, target.x + 3.5 * H)) - eye.x) * outer;
		// Въезд в трубу — сквозь падающую губу, поэтому до середины трубы стенка не мешает
		const bool entering = inside && (offset - want).Len() > 0.9;
		const double gap = entering ? -1e9 : Clearance * (1 - 0.35 * t);
		for (int i = 0; i < 4; i++) {
			const WaveSample& s = model.Sample(eye, time, sample);
			if (s.distance >= gap) break;
			eye += (down ? V3(0, 1.5, 0) : s.normal) * (gap - s.distance + 0.01);
		}
		offset = eye - target;
		if (!down) Approach(dt, target, target + (session.head - target) * 0.6, velocity, model, time);
		else { boom = 1; boomRate = 0; }

		V3 ahead = target - eye;
		ahead.y = 0;
		ahead = (ahead.Unit() + dir) * 0.5;
		V3 wantLook = ahead * (down ? 0 : Look * (1 - 0.2 * t));
		wantLook.y += 0.55 + 0.25 * t;
		look = fresh ? wantLook : Mix(look, wantLook, ease(0.12));
		aim = target + look;
		if (yaw != 0 || pitch != 0) Orbit(dt, target, down, model, time);

		if (dt > 0) {
			const double a = Shake * std::exp(-std::abs(session.gap) / (2 * H)) * Clamp((speed - 5) / 8, 0, 1) * std::min(1.6, H / 2.2);
			eye.x += std::sin(time * 31) * a * 0.5;
			eye.y += std::sin(time * 37 + 1) * a * 0.5;
			aim.y += std::sin(time * 29 + 2) * a;
		}
		fov += (Mix(FovSlow, FovFast, Clamp((speed - SpeedSlow) / (SpeedFast - SpeedSlow), 0, 1)) - fov) * ease(0.5);
		fresh = false;
	}

private:
	V3 offset, rate, look, dir{0, 0, 1};
	WaveSample sample;
	double tube = 0, close = 0, yaw = 0, pitch = 0, reach = 1, climb = 0, boom = 1, boomRate = 0, outer = 1;
	bool fresh = true, inside = false;

	/** Самая ближняя к берегу точка губы и пены выше сёрфера: перед ней и держимся */
	double LipX(WaveModel& model, double z, double y, double time) {
		double x = -1e9;
		for (double u = wave::UCrest - 1; u <= wave::UFoot; u += 0.75) {
			const V3& p = model.SurfaceAt(u, z, time, sample).point;
			if (p.y > y) x = std::max(x, p.x);
		}
		return x;
	}

	/** Губа вот-вот закроет сёрфера: подъезжаем к нему заранее, по ещё открытому лучу, и оказываемся в трубе вместе с ним */
	void Approach(double dt, const V3& target, const V3& pivot, const V3& velocity, WaveModel& model, double time) {
		const V3 ray = eye - pivot;
		if (model.Sample(pivot, time, sample).distance < 0.1) { eye = pivot + ray * boom; Dry(target, model, time); return; } // самого накрыло
		const double near = std::min(1.0, 2.6 / ray.Len()), margin = 0.02 + 0.33 * close, open = FreePart(pivot, ray, near, model, time, 30, margin);
		double soon = open;
		// Запас у губы больше; на открытой волне подъезжаем, только если вода и правда закроет сёрфера
		for (double ahead : {0.2, 0.4, 0.6, 0.8}) soon = std::min(soon, FreePart(pivot + velocity * ahead, ray, near, model, time + ahead, 30, margin));
		if (fresh) { boom = soon; boomRate = 0; }
		const double w = soon < boom ? 8 : 2.2, h = std::min(dt, 0.05), k = 1 / ((1 + w * h) * (1 + w * h));
		boomRate = (boomRate - (boom - soon) * (w * w * h)) * k;
		boom += boomRate * h;
		if (boom > open) { boom = open; boomRate = std::min(0.0, boomRate); }
		eye = pivot + ray * boom;
		Dry(target, model, time);
	}
	/** Последняя проверка: глаз не в воде */
	void Dry(const V3& target, WaveModel& model, double time) {
		for (int i = 0; i < 6; i++) {
			const WaveSample& s = model.Sample(eye, time, sample);
			if (s.distance >= 0.22) return;
			eye += s.normal * (0.23 - s.distance);
			const V3 d = eye - target;
			if (d.Len() < 1.6) eye = target + d.Unit() * 1.6;
		}
	}

	/** Какая доля луча от сёрфера к камере свободна от воды */
	double FreePart(const V3& pivot, const V3& ray, double near, WaveModel& model, double time, int steps = orbit::Steps, double margin = orbit::Margin) {
		const double step = (1 - near) / steps;
		for (int i = 1; i <= steps; i++)
			if (model.Sample(pivot + ray * (near + step * i), time, sample).distance < margin) return near + step * (i - 1);
		return 1;
	}

	void Orbit(double dt, const V3& target, bool down, WaveModel& model, double time) {
		using namespace orbit;
		const V3 pivot = target + V3(0, Pivot, 0), up(0, 1, 0);
		V3 arm = eye - pivot, at = aim - pivot;
		const double rise = std::atan2(arm.y, std::hypot(arm.x, arm.z));
		pitch = Clamp(pitch, std::min(0.0, Low - rise), std::max(0.0, High - rise));
		const Quat around = Quat::Axis(up, yaw);
		const V3 right = around.Rotate(V3(-arm.z, 0, arm.x).Unit());
		arm = around.Rotate(arm);
		at = around.Rotate(at);
		const double near = std::min(1.0, Near / arm.Len()), base = rise + pitch;
		double lift = 0;
		if (!down) {
			double best = -1;
			for (int i = 0; i <= Climbs && best < Enough; i++) {
				const double extra = std::min(i * Climb, std::max(0.0, High - base)), f = FreePart(pivot, Quat::Axis(right, pitch + extra).Rotate(arm), near, model, time);
				if (f > best + 0.02) { best = f; lift = extra; }
			}
		}
		climb += (lift - climb) * (1 - std::exp(-dt / ClimbTime));
		const Quat tilt = Quat::Axis(right, pitch + climb);
		arm = tilt.Rotate(arm);
		at = tilt.Rotate(at);
		const double open = down ? 1 : FreePart(pivot, arm, near, model, time);
		reach = open < reach ? open : reach + (open - reach) * (1 - std::exp(-dt / Release));
		eye = pivot + arm * reach;
		for (int i = 0; i < 4; i++) {
			const WaveSample& s = model.Sample(eye, time, sample);
			if (s.distance >= Margin) break;
			eye += (down ? up : s.normal) * (Margin - s.distance + 0.01);
		}
		aim = pivot + at * (reach * Clamp(reach / 0.6, 0, 1));
	}
};

} // namespace crest
