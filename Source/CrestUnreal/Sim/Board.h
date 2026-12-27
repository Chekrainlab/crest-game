#pragma once
// Доска с сёрфером — твёрдое тело с 6 степенями свободы. Перенос src/physics/surfboard.ts, коэффициенты те же.
#include "Wave.h"

namespace crest {

struct Tuning {
	double liftSlope = 1.7, friction = 0.0035, noseDrag = 0.9, conform = 0.65, cavity = 0.16, finSlope = 3, finStall = 20, railSlope = 1, assist = 0.5;
};

namespace rider {
constexpr double Mass = 75, Volume = 0.074, ComHeight = 0.14, CrouchDrop = 0.14, CrouchTime = 0.11, ExtendTime = 0.06, PaddleForce = 260, PaddleTopSpeed = 4.5;
constexpr double HandDrag = 0.011, TrimX = -0.2, ProneTrimX = -0.03, ShiftX = 0.38, ShiftZ = 0.11, ShiftTime = 0.07, ProneHeight = 0.28, StandHeight = 1.7;
constexpr double ProneDrag = 0.035, StandDrag = 0.45, AirDrag = 0.45, LooseMass = 9, LooseInertia = 0.16;
constexpr double Inertia[3] = {2.6, 5, 9};
}
namespace assist {
constexpr double RollStiffness = 130, PitchStiffness = 14, Damping = 30, ShiftGain = 4, ShiftDamping = 0.6, LeanAngle = 1.08, Landing = 0.45;
}

struct BoardParams {
	double mass = 3, length = 1.85, width = 0.48, thickness = 0.06, volume = 0.03, noseRocker = 0.13, tailRocker = 0.05, finArea = 0.03, finX = -0.72;
	/** Моменты инерции относительно короткой доски: крен, поворот, нос вверх-вниз */
	double inertia[3] = {1, 1, 1};
	/** Где стоит сёрфер вдоль доски: м от середины */
	double standX = rider::TrimX;
	/** 0 — короткая, 1 — «рыба», 2 — лонгборд. Отличаются только размерами и массой, скрытых бонусов нет */
	static BoardParams Of(int kind) {
		if (kind == 1) return {3.2, 1.7, 0.54, 0.064, 0.034, 0.15, 0.03, 0.026, -0.6, {1.05, 0.9, 0.9}, -0.24};
		if (kind == 2) return {6.5, 2.75, 0.58, 0.075, 0.068, 0.24, 0.06, 0.036, -1.05, {1.35, 2.2, 1.9}, -0.42};
		return {};
	}
	double Rocker(double x) const { const double t = 2 * x / length; return (t > 0 ? noseRocker : tailRocker) * std::pow(std::abs(t), 2.4); }
};

class Surfboard {
public:
	static constexpr int Stations = 5, Panels = Stations * 3, Substeps = 4;
	static constexpr double WaterDensity = 1025, AirDensity = 1.2, MaxSpeed = 40, MaxSpin = 22;
	enum Kind { Gravity, Buoyancy, Lift, Drag, Side, Body, Kinds };

	BoardParams board;
	Tuning tuning;
	/** Общий центр масс */
	V3 position, velocity, angularMomentum, omega, prevPosition, prevOffset, offset, leash;
	Quat orientation, prevOrientation;
	double lean = 0, trim = 0, stance = 1, crouch = 0, hand = 0, paddle = 0;
	bool loose = false;
	double extraAssist = 0, sunk = 0, wetted = 0, airTime = 0, noseBuried = 0, slip = 0, waterSpeed = 0, load = 0;
	bool stalled = false;
	int faults = 0;
	V3 forces[Kinds];
	V3 surfaceNormal{0, 1, 0}, forward{1, 0, 0}, up{0, 1, 0}, right{0, 0, 1};

	Surfboard() { SetBoard(board); }

	double Mass() const { return board.mass + (loose ? rider::LooseMass : rider::Mass); }
	double Roll() const { return std::atan2(-Dot(surfaceNormal, right), Dot(surfaceNormal, up)); }

	void SetBoard(const BoardParams& b) {
		board = b;
		panelLength = b.length / Stations;
		for (int i = 0; i < 3; i++) inertia[i] = rider::Inertia[i] * b.inertia[i];
		double total = 0;
		for (int i = 0; i < Stations; i++) {
			const double x = (i + 0.5) * panelLength - b.length / 2, t = x / (b.length / 2), w = b.width * std::sqrt(1 - std::pow(std::abs(t), 3));
			const double r = t > 0 ? b.noseRocker : b.tailRocker, y = r * std::pow(std::abs(t), 2.4) - b.thickness / 2;
			const double slope = (r * 2.4 * std::pow(std::abs(t), 1.4) * Sign(t)) / (b.length / 2);
			for (int k = 0; k < 3; k++) {
				Panel& p = panels[i * 3 + k];
				p.local = {x, y, ((k - 1) * w) / 3};
				p.normal = V3(-slope, 1, 0).Unit();
				p.area = (w / 3) * panelLength;
				p.rail = k - 1;
				p.nose = i == Stations - 1 ? 1 : i == Stations - 2 ? 0.35 : 0;
				total += p.area;
			}
		}
		for (Panel& p : panels) p.volume = (b.volume * p.area) / total;
	}

	/** Ставит доску: середина в point, палуба по normal, нос по heading */
	void Place(const V3& point, const V3& normal, const V3& heading, const V3& speed) {
		up = normal.Unit();
		forward = (heading - up * Dot(heading, up)).Unit();
		right = Cross(forward, up);
		orientation = Quat::Basis(forward, up, right);
		velocity = speed;
		angularMomentum = omega = leash = V3();
		lean = trim = crouch = hand = paddle = 0;
		loose = false;
		offset = TargetOffset();
		position = point + orientation.Rotate(offset);
		airTime = 0;
		contactTime = 1;
		SavePrevious();
		UpdateAxes();
	}

	/** Середина доски и поворот между двумя последними шагами */
	void Interpolate(double alpha, V3& p, Quat& q) const {
		q = Quat::Slerp(prevOrientation, orientation, alpha);
		p = Mix(prevPosition, position, alpha) - q.Rotate(Mix(prevOffset, offset, alpha));
	}

	void Step(WaveModel& model, double time, double dt) {
		SavePrevious();
		UpdateAxes();
		for (int i = 0; i < Panels; i++) {
			spot[i] = orientation.Rotate(panels[i].local) + center;
			model.Sample(spot[i], time, water[i]);
		}
		TrackSurface(dt);
		ConformWater();
		const double h = dt / Substeps, blend = 1 - std::exp(-h / rider::ShiftTime);
		for (int n = 0; n < Substeps; n++) {
			V3 d = TargetOffset() - offset;
			const double vertical = d.y;
			d *= blend;
			d.y = vertical * (1 - std::exp(-h / (vertical > 0 ? rider::ExtendTime : rider::CrouchTime)));
			offset += d;
			offsetRate = orientation.Rotate(d / h);
			UpdateAxes();
			ComputeForces(n * h, h);
			velocity += force * (h / Mass());
			const double fast = velocity.Len();
			if (fast > MaxSpeed) velocity *= MaxSpeed / fast;
			angularMomentum += torque * h;
			UpdateOmega();
			const double spin = omega.Len();
			if (spin > MaxSpin) { angularMomentum *= MaxSpin / spin; UpdateOmega(); }
			position += velocity * h;
			const double angle = omega.Len() * h;
			if (angle > 1e-12) {
				orientation = (Quat::Axis(omega.Unit(), angle) * orientation).Unit();
				UpdateOmega();
			}
		}
		UpdateAxes();
		contactTime = airTime > 0.05 ? 0 : contactTime + dt;
		airTime = wetted > 0.01 ? 0 : airTime + dt;
		load = (force - forces[Gravity]).Len() / (Mass() * wave::Gravity);
		if (!std::isfinite(position.Len2() + velocity.Len2() + orientation.x + omega.Len2())) {
			faults++;
			position = prevPosition; orientation = prevOrientation; offset = prevOffset;
			velocity = angularMomentum = omega = V3();
			UpdateAxes();
		}
	}

private:
	struct Panel { V3 local, normal; double area = 0, volume = 0, rail = 0, nose = 0; };
	Panel panels[Panels];
	WaveSample water[Panels];
	V3 spot[Panels];
	V3 force, torque, offsetRate, center, surfaceTurn, lastNormal{0, 1, 0};
	double panelLength = 0, contactTime = 1, inertia[3] = {};

	V3 TargetOffset() const {
		if (loose) return {};
		const double k = rider::Mass / Mass();
		return {k * (rider::ProneTrimX + (board.standX - rider::ProneTrimX) * stance + Clamp(trim, -1, 1) * rider::ShiftX), k * (rider::ComHeight - rider::CrouchDrop * crouch), k * Balance() * rider::ShiftZ};
	}

	/** Команда игрока плюс то, чем сёрфер сам ловит равновесие (в меру assist) */
	double Balance() const {
		const double help = std::min(1.0, tuning.assist + extraAssist);
		if (help <= 0 || wetted <= 0 || airTime > 0) return Clamp(lean, -1, 1);
		const double error = lean * WantedLean() - Roll();
		return Clamp(lean * (1 - 0.7 * help) + help * (assist::ShiftGain * error - assist::ShiftDamping * (Dot(omega, forward) - Dot(surfaceTurn, forward))), -1, 1);
	}

	double WantedLean() const {
		return assist::LeanAngle * (1 - 0.3 * Clamp((load - 2.2) / 1.6, 0, 1)) * (0.6 + 0.4 * Clamp(load / 1.1, 0, 1)) * (0.3 + 0.7 * Clamp(contactTime / assist::Landing, 0, 1));
	}

	void TrackSurface(double dt) {
		V3 n;
		for (const WaveSample& w : water) n += w.normal;
		n = n.Unit();
		V3 turn = Cross(lastNormal, n) / dt;
		if (airTime > 0 || turn.Len2() > 64) turn = V3();
		surfaceTurn = Mix(surfaceTurn, turn, 1 - std::exp(-dt / 0.04));
		lastNormal = n;
	}

	void SavePrevious() { prevPosition = position; prevOrientation = orientation; prevOffset = offset; }

	void UpdateAxes() {
		forward = orientation.Rotate({1, 0, 0});
		up = orientation.Rotate({0, 1, 0});
		right = orientation.Rotate({0, 0, 1});
		center = position - orientation.Rotate(offset);
	}

	/** ω = R·I⁻¹·Rᵀ·L */
	void UpdateOmega() {
		const double m = loose ? rider::LooseInertia : 1;
		const V3 o = orientation.Conj().Rotate(angularMomentum);
		omega = orientation.Rotate({o.x / (inertia[0] * m), o.y / (inertia[1] * m), o.z / (inertia[2] * m)});
	}

	void Apply(Kind kind, const V3& dir, double magnitude, const V3& arm) {
		const V3 f = dir * magnitude;
		force += f;
		forces[kind] += f;
		torque += Cross(arm, f);
	}

	static double SideCoefficient(double angle, double slope, double stall) {
		const double a = std::abs(angle);
		if (a <= stall) return slope * angle;
		const double k = Clamp((a - stall) / 0.25, 0, 1);
		return Sign(angle) * slope * stall * (1 - 0.55 * k * k * (3 - 2 * k));
	}

	/** Доска продавливает воду под собой: плоскость воды в каждой точке частично усредняется по всей доске */
	void ConformWater() {
		const double k = tuning.conform;
		if (k <= 0) return;
		V3 avgN, avgV;
		double avgD = 0;
		for (const WaveSample& w : water) { avgN += w.normal; avgV += w.velocity / Panels; }
		avgN = avgN.Unit();
		for (const WaveSample& w : water) avgD += Dot(w.point, avgN) / Panels;
		for (int i = 0; i < Panels; i++) {
			WaveSample& w = water[i];
			if (Dot(w.normal, avgN) < 0.4) continue; // другая сторона губы — чужая вода
			const double own = Dot(w.point - spot[i], w.normal), mean = avgD - Dot(spot[i], avgN), depth = own + (mean - own) * k;
			w.normal = Mix(w.normal, avgN, k).Unit();
			w.velocity = Mix(w.velocity, avgV, k);
			w.point = spot[i] + w.normal * depth;
		}
	}

	void ComputeForces(double elapsed, double h) {
		const double rho = WaterDensity, g = wave::Gravity, thick = board.thickness, stall = tuning.finStall * Pi / 180;
		const Tuning& T = tuning;
		for (V3& f : forces) f = V3();
		torque = V3();
		force = forces[Gravity] = {0, -Mass() * g, 0};
		double wetArea = 0, area = 0, nose = 0, deckDepth = 0, flowSpeed = 0;
		surfaceNormal = V3();

		for (int i = 0; i < Panels; i++) {
			const Panel& p = panels[i];
			const WaveSample& w = water[i];
			spot[i] = orientation.Rotate(p.local) + center;
			const V3 arm = spot[i] - position, rel = Cross(omega, arm) + velocity - offsetRate - w.velocity;
			surfaceNormal += w.normal;
			area += p.area;
			const double V = rel.Len();
			flowSpeed += V / Panels;
			// Плоскость воды едет вместе с водой
			const double depth = -Dot(spot[i] - w.point - w.velocity * elapsed, w.normal);
			deckDepth += (depth - thick) / Panels;
			if (depth <= 0) continue;
			const double wet = Clamp(depth / 0.035, 0, 1), immersed = Clamp(depth / thick, 0, 1);
			const V3 bottom = orientation.Rotate(p.normal);
			const double into = -Dot(rel, bottom);
			// На ходу за кромкой глиссирующего дна держится воздушная каверна
			const double cavity = T.cavity * Clamp(into / (0.08 * V + 1e-6), 0, 1) * Clamp((V - 1.5) / 4, 0, 1);
			const double deck = Clamp((depth - thick - cavity) / 0.05, 0, 1);
			wetArea += wet * p.area;
			nose += p.nose * deck;
			Apply(Buoyancy, w.normal, rho * g * p.volume * immersed, arm);
			if (V < 1e-5) continue;
			// Глиссирование: L = ½ρV²S·CL(α)
			const double contact = into > 0 ? wet : 0.08 * wet + 0.92 * deck;
			const double c = 0.5 * rho * V * p.area * T.liftSlope * contact, k = loose ? rider::LooseInertia : 1;
			const double yielding = 1 / Mass() + (p.local.z * p.local.z) / (inertia[0] * k) + (p.local.x * p.local.x) / (inertia[2] * k);
			Apply(Lift, bottom, (c * into) / (1 + c * h * 3 * yielding), arm);
			Apply(Drag, rel, -0.5 * rho * V * p.area * T.friction * (wet + deck), arm);
			if (p.nose > 0 && deck > 0) {
				const double frontal = (board.width * 0.16 * p.nose * (0.25 + 0.75 * stance)) / 3;
				Apply(Drag, rel, -0.5 * rho * V * frontal * T.noseDrag * deck, arm);
			}
			if (p.rail != 0) {
				const double side = Dot(rel, right), along = Dot(rel, forward), angle = std::atan2(side, std::abs(along) + 1e-3);
				Apply(Side, right, -0.5 * rho * (side * side + along * along) * panelLength * thick * immersed * SideCoefficient(angle, T.railSlope, stall), arm);
			}
		}

		// Плавники: общая точка под хвостом
		const WaveSample& tail = water[1];
		const V3 fin = orientation.Rotate({board.finX, -thick / 2 - 0.06, 0}) + center, finArm = fin - position;
		const double finWet = Clamp(-Dot(fin - tail.point - tail.velocity * elapsed, tail.normal) / 0.08, 0, 1);
		const V3 finFlow = Cross(omega, finArm) + velocity - offsetRate - tail.velocity;
		const double side = Dot(finFlow, right), along = Dot(finFlow, forward), flow2 = side * side + along * along;
		slip = finWet > 0 && flow2 > 1 ? std::atan2(side, std::abs(along)) : 0;
		stalled = std::abs(slip) > stall;
		if (finWet > 0) {
			const double angle = std::atan2(side, std::abs(along) + 1e-3), q = 0.5 * rho * board.finArea * finWet, sn = std::sin(angle);
			Apply(Side, right, -q * flow2 * SideCoefficient(angle, T.finSlope, stall), finArm);
			Apply(Drag, finFlow, -q * std::sqrt(flow2) * (0.012 + 1.1 * sn * sn), finArm);
		}

		wetted = wetArea / area;
		noseBuried = Clamp(nose / 3, 0, 1);
		waterSpeed = flowSpeed;
		surfaceNormal = surfaceNormal.Unit();
		sunk = loose ? 0 : Clamp(deckDepth / Mix(rider::ProneHeight, rider::StandHeight, stance), 0, 1);
		const V3 mid = velocity - water[(Stations >> 1) * 3 + 1].velocity;
		if (sunk > 0) {
			Apply(Body, surfaceNormal, rho * g * rider::Volume * sunk, up * 0.12);
			Apply(Body, mid, -0.5 * rho * Mix(rider::ProneDrag, rider::StandDrag, stance) * sunk * mid.Len(), {});
		}
		Apply(Drag, velocity, -0.5 * AirDensity * rider::AirDrag * (loose ? 0.3 : 1 - 0.4 * crouch) * velocity.Len(), {});

		if (!loose) {
			const double wet = std::min(1.0, wetted * 3);
			if (paddle > 0 && wet > 0) {
				const double push = 1 - Dot(mid, forward) / rider::PaddleTopSpeed;
				if (push > 0) Apply(Body, forward, rider::PaddleForce * paddle * push * wet, {});
			}
			if (hand > 0 && wet > 0) Apply(Body, mid, -0.5 * rho * rider::HandDrag * hand * mid.Len(), {});
		} else if (leash.Len2() > 0) {
			const double pull = leash.Len();
			Apply(Body, leash / pull, std::min(pull, 900.0), forward * (-board.length / 2));
		}

		// Слабый момент к желаемому крену относительно воды. В воздухе его нет
		if (T.assist > 0 && wetted > 0 && !loose) {
			const double k = std::min(1.0, T.assist + extraAssist) * std::min(1.0, wetted * 12), top = Dot(surfaceNormal, up);
			const double roll = std::atan2(-Dot(surfaceNormal, right), top), pitch = std::atan2(-Dot(surfaceNormal, forward), top);
			const double rollTorque = assist::RollStiffness * (lean * WantedLean() - roll) - assist::Damping * (Dot(omega, forward) - Dot(surfaceTurn, forward));
			const double pitchTorque = -assist::PitchStiffness * pitch - assist::Damping * (Dot(omega, right) - Dot(surfaceTurn, right));
			torque += forward * (k * inertia[0] * rollTorque) + right * (k * inertia[2] * pitchTorque);
		}
	}
};

} // namespace crest
