#pragma once
// Тело сёрфера: суставы, поза из состояния физики и падение. Перенос src/surfer/{skeleton,animator,ragdoll}.ts.
#include "Session.h"

namespace crest {

/** Левая нога — передняя */
enum Joint { Pelvis, Chest, Neck, Head, ShL, ShR, ElL, ElR, HaL, HaR, HpL, HpR, KnL, KnR, AnL, AnR, ToL, ToR, Joints };

namespace body {
constexpr double Thigh = 0.43, Shin = 0.43, UpperArm = 0.29, ForeArm = 0.31, Spine = 0.43, NeckLen = 0.08, HeadLen = 0.17, Shoulder = 0.185, Hip = 0.095, Foot = 0.17, Ankle = 0.085;
}

struct Pose {
	V3 joints[Joints];
	V3 faceHips{0, 0, 1}, faceChest{0, 0, 1}, faceHead{0, 0, 1};
	V3 sole[2];            // куда смотрит верх стопы; ноль — определить по голени
	double heel[2] = {0, 0};  // подъём пятки, рад
	double wrist[2] = {0, 0}; // сгиб кисти: плюс — к ладони
	double curl[2] = {0.2, 0.2}; // сгиб пальцев
};

/** Стойка привязки: ноги прямые, руки в стороны, лицом к +Z, левая сторона — +X */
inline const Pose& BindPose() {
	static const Pose bind = [] {
		using namespace body;
		Pose p;
		V3* j = p.joints;
		const double hip = Ankle + Shin + Thigh, chest = hip + 0.04 + Spine;
		j[Pelvis] = {0, hip + 0.04, 0}; j[Chest] = {0, chest, 0}; j[Neck] = {0, chest + NeckLen, 0}; j[Head] = {0, chest + NeckLen + HeadLen, 0.01};
		for (int k = 0; k < 2; k++) {
			const double s = k ? -1 : 1;
			j[ShL + k] = {s * Shoulder, chest, 0}; j[ElL + k] = {s * (Shoulder + UpperArm), chest, 0}; j[HaL + k] = {s * (Shoulder + UpperArm + ForeArm), chest, 0};
			j[HpL + k] = {s * Hip, hip, 0}; j[KnL + k] = {s * Hip, Ankle + Shin, 0}; j[AnL + k] = {s * Hip, Ankle, 0}; j[ToL + k] = {s * Hip, 0.025, Foot};
		}
		return p;
	}();
	return bind;
}

/** Кость скелета: +Y вдоль кости, +Z как можно ближе к «лицу» */
constexpr int Bones = 13;
struct BoneFrame { V3 origin; Quat turn; };
inline BoneFrame BoneOf(const Pose& p, int bone, bool bind) {
	static constexpr int Ends[Bones][3] = {{Pelvis, Chest, 0}, {Chest, Neck, 1}, {Neck, Head, 2}, {ShL, ElL, 1}, {ShR, ElR, 1}, {ElL, HaL, 1}, {ElR, HaR, 1},
		{HpL, KnL, 0}, {HpR, KnR, 0}, {KnL, AnL, 0}, {KnR, AnR, 0}, {AnL, ToL, 3}, {AnR, ToR, 3}};
	const int* e = Ends[bone];
	const V3 from = p.joints[e[0]], y = (p.joints[e[1]] - from).Unit();
	V3 face = e[2] == 0 ? p.faceHips : e[2] == 1 ? p.faceChest : p.faceHead;
	if (e[2] == 3) face = bind ? V3(0, 1, 0) : (p.joints[bone == 11 ? KnL : KnR] - from).Unit();
	V3 x = Cross(y, face);
	if (x.Len2() < 1e-6) x = {y.y, -y.x, 0};
	x = x.Unit();
	return {from, Quat::Basis(x, y, Cross(x, y))};
}

/** Двухкостная IK: по корню, цели и направлению сгиба находит средний сустав и достижимый конец */
inline void SolveTwoBone(const V3& root, const V3& target, double l1, double l2, const V3& pole, V3& mid, V3& end) {
	V3 d = target - root;
	const double raw = d.Len();
	d = raw < 1e-5 ? V3(0, -1, 0) : d / raw;
	const double len = std::min((l1 + l2) * 0.9995, std::max(std::abs(l1 - l2) + 0.02, raw));
	V3 side = pole - d * Dot(pole, d);
	if (side.Len2() < 1e-8) { side = {d.y, -d.x, 0.01}; side -= d * Dot(side, d); }
	side = side.Unit();
	const double a = (l1 * l1 - l2 * l2 + len * len) / (2 * len), h = std::sqrt(std::max(0.0, l1 * l1 - a * a));
	const V3 from = root;
	mid = from + d * a + side * h;
	end = from + d * len;
}

/** Процедурная анимация: поза строится каждый кадр из физики, стопы стоят на доске точно */
class Animator {
public:
	Pose pose;

	void Reset() {
		squat = 0.4;
		squatRate = lean = trim = wallTouch = air = 0;
		felt = body_ = {0, 1, 0};
		swingReady = false;
	}

	void Update(double dt, const Surfboard& board, const V3& center, const Quat& q, const Session& session, WaveModel& model, double time) {
		using namespace body;
		V3* j = pose.joints;
		const V3 f = q.Rotate({1, 0, 0}), u = q.Rotate({0, 1, 0}), r = q.Rotate({0, 0, 1});
		auto k = [dt](double tau) { return 1 - std::exp(-dt / tau); };

		// Куда «давит» перегрузка: сёрфер держит корпус вдоль неё
		const V3 push = board.forces[Surfboard::Buoyancy] + board.forces[Surfboard::Lift] + board.forces[Surfboard::Side];
		const double load = push.Len() / (board.Mass() * 9.81);
		felt = (load > 0.2 ? Mix(felt, push.Unit(), k(0.12)) : Mix(felt, u, k(0.15))).Unit();
		body_ = u * 0.5 + felt * 0.35;
		body_.y += 0.3;
		body_ = body_.Unit();

		lean += (board.lean - lean) * k(0.09);
		trim += (board.trim - trim) * k(0.12);
		air += ((board.airTime > 0.08 ? 1 : 0) - air) * k(0.08);
		const double want = Clamp(0.34 + 0.24 * (load - 1) + 0.5 * std::max(board.crouch, session.tubeBlend) + 0.12 * std::abs(lean) + 0.35 * air, 0.12, 1), h1 = std::min(dt, 0.033);
		squatRate += ((want - squat) * 190 - squatRate * 22) * h1;
		squat = Clamp(squat + squatRate * h1, 0.08, 1);
		const double s = squat;
		if (board.velocity.Len2() > 1) look = Mix(look, board.velocity.Unit(), k(0.15)).Unit();

		const double L = board.board.length, back = board.board.standX - rider::TrimX; // на лонгборде стоят дальше сзади
		footL = Deck(board, center, q, std::min(0.42, L * 0.17) + back, 0.01, Ankle);
		footR = Deck(board, center, q, std::max(-0.62, -L * 0.29) + back, -0.01, Ankle);
		j[Pelvis] = Mix(footR, footL, 0.46 + 0.16 * trim) + body_ * (0.84 - 0.42 * s) + r * (-0.05 - 0.13 * s + 0.1 * lean);
		pose.faceHips = (r + f * 0.45).Unit();
		pose.faceChest = (r * 0.85 + f * (0.55 + 0.20 * std::abs(lean))).Unit();
		pose.faceChest = (pose.faceChest + r * (0.30 * lean)).Unit(); // корпус начинает поворот раньше доски
		const double breath = std::sin(time * 1.9), bend = 0.18 + 0.75 * s + 0.018 * breath;
		Torso(pose, (body_ * std::cos(bend) + r * (std::sin(bend) * 0.8) + f * (std::sin(bend) * 0.35)).Unit(), body_, 0.55);

		// Руки: передняя ведёт, задняя балансирует
		const double sway = Clamp(Dot(board.omega, f) * 0.12, -0.3, 0.3);
		// Направления считаются от плеч и груди: так рука не уходит за спину и локоть остаётся мягким в любом повороте
		V3 out = (j[ShL] - j[ShR]).Unit();
		out = (out - body_ * (Dot(out, body_) * 0.65)).Unit(); // корпус наклонён, а руки держатся ближе к горизонту
		V3 front = pose.faceChest - body_ * Dot(pose.faceChest, body_);
		front = (front - out * Dot(front, out)).Unit();
		const V3 dirL = (out * 0.74 + front * (0.60 + 0.12 * lean) + body_ * Clamp(-0.34 + 0.16 * s - 0.30 * lean - sway, -0.75, 0.22)).Unit();
		const V3 dirR = (out * -0.90 + front * (0.17 + 0.08 * s - 0.10 * lean) + body_ * Clamp(-0.28 + 0.14 * s + 0.24 * lean + sway, -0.65, 0.10)).Unit();
		V3 handL = j[ShL] + dirL * ((UpperArm + ForeArm) * (0.94 - 0.06 * s));
		V3 handR = j[ShR] + dirR * ((UpperArm + ForeArm) * (0.92 - 0.07 * s));
		// Мелкая работа балансом: тем заметнее, чем сильнее трясёт доску
		const double busy = 0.010 + 0.030 * std::min(1.0, std::abs(load - 1)) + 0.010 * std::min(1.0, board.velocity.Len() / 14);
		auto Wave3 = [&](double a) { return f * (std::sin(time * 1.7 + a) + 0.5 * std::sin(time * 4.1 + a * 2)) + u * (std::sin(time * 2.3 + a * 1.7) + 0.6 * std::sin(time * 5.3 + a)) + r * std::sin(time * 1.3 + a * 0.6); };
		handL += Wave3(0.4) * busy;
		handR += Wave3(2.9) * busy;
		// Руки живут на «пружинах»: отстают от корпуса и чуть перелетают
		V3* hand2[2] = {&handL, &handR};
		for (int k2 = 0; k2 < 2; k2++) {
			const V3 want = *hand2[k2] - j[Chest];
			if (!swingReady) { swing[k2] = want; swingRate[k2] = V3(); }
			const int parts = std::max(1, int(std::ceil(dt / 0.008)));
			for (int n = 0; n < parts; n++) {
				const double h = std::min(dt, 0.1) / parts;
				swingRate[k2] += ((want - swing[k2]) * 210 - swingRate[k2] * 19) * h;
				swing[k2] += swingRate[k2] * h;
			}
			const V3 d = swing[k2] - want;
			if (d.Len() > 0.22) swing[k2] = want + d.Unit() * 0.22;
			*hand2[k2] = j[Chest] + swing[k2];
		}
		swingReady = true;
		if (air > 0.02) { // в полёте задняя рука держит кант
			handR = Mix(handR, Deck(board, center, q, -0.05, board.board.width / 2, 0.02), air);
			handL += body_ * (0.35 * air);
		}
		const bool touching = session.phase == Phase::Ride && (board.hand > 0 || session.inTube);
		wallTouch += ((touching ? 1 : 0) - wallTouch) * k(0.12);
		if (wallTouch > 0.02) {
			const V3 w = model.Sample(j[Chest] + r * (session.side * 0.55) - f * 0.1, time, wall).point;
			V3& hand = session.side > 0 ? handR : handL;
			if ((w - j[session.side > 0 ? ShR : ShL]).Len() < 0.85) hand = Mix(hand, w, wallTouch);
		}
		const V3 pole = body_ * -0.7 - pose.faceChest * 0.5;
		SolveTwoBone(j[ShL], handL, UpperArm, ForeArm, pole, j[ElL], j[HaL]);
		SolveTwoBone(j[ShR], handR, UpperArm, ForeArm, pole, j[ElR], j[HaR]);
		Legs(f, r);
		const V3 toeL = (r + f * 0.65).Unit(), toeR = (r + f * 0.08).Unit();
		j[ToL] = j[AnL] + toeL * Foot - u * 0.06;
		j[ToR] = j[AnR] + toeR * Foot - u * 0.06;
		// Взгляд: туда, куда поедет доска; раз в несколько секунд — короткий взгляд вверх на гребень
		const double glance = Smooth(0.88, 0.97, std::sin(time * 0.93)) * (1 - air);
		const V3 ahead = (look + r * (0.45 * lean) + (V3(-0.55, 0.35, 0)) * glance).Unit();
		gaze = Mix(gaze, ahead, k(0.14)).Unit();
		pose.faceHead = (gaze - body_ * (Dot(gaze, body_) * 0.7)).Unit();

		pose.sole[0] = pose.sole[1] = u;
		pose.heel[0] = 0.05 * Smooth(0.5, 1, s);
		pose.heel[1] = 0.10 + 0.34 * Smooth(0.2, 0.9, s) + 0.10 * std::max(0.0, trim);
		const double loose = 0.04 * std::sin(time * 1.1), tense = 0.06 * std::min(1.0, std::abs(lean));
		pose.wrist[0] = -0.04 - tense + 0.8 * loose;
		pose.wrist[1] = 0.02 - tense - loose;
		pose.curl[0] = 0.20 + 0.06 * s + loose;
		pose.curl[1] = Mix(0.26 + 0.08 * s - loose, 1.05, air); // в полёте пальцы держат кант
		if (wallTouch > 0.02) {
			const int w = session.side > 0 ? 1 : 0;
			pose.wrist[w] = Mix(pose.wrist[w], -0.55, wallTouch);
			pose.curl[w] = Mix(pose.curl[w], -0.05, wallTouch);
		}

		if (board.stance < 0.999) {
			Lying(dt, board, center, q, session, f, u, r);
			MixUp(Ease(board.stance), board, center, q, f, u, r);
		}
	}

private:
	Pose prone;
	V3 body_{0, 1, 0}, felt{0, 1, 0}, look{1, 0, 0}, gaze{1, 0, 0}, footL, footR, swing[2], swingRate[2];
	bool swingReady = false;
	WaveSample wall;
	double squat = 0.4, squatRate = 0, lean = 0, trim = 0, wallTouch = 0, air = 0, stroke = 0, paddle = 0;

	static double Ease(double t) { return Smooth(0, 1, t); }
	static V3 Deck(const Surfboard& b, const V3& center, const Quat& q, double x, double z, double h) { return q.Rotate({x, b.board.Rocker(x) + b.board.thickness / 2 + h, z}) + center; }

	static void Torso(Pose& P, const V3& spine, const V3& up, double headUp) {
		using namespace body;
		V3* j = P.joints;
		j[Chest] = j[Pelvis] + spine * Spine;
		j[Neck] = j[Chest] + spine * NeckLen;
		j[Head] = j[Neck] + Mix(spine, up, headUp).Unit() * HeadLen;
		V3 left = Cross(spine, P.faceChest).Unit();
		j[ShL] = j[Chest] + left * Shoulder;
		j[ShR] = j[Chest] - left * Shoulder;
		const V3 c = Mix(spine, up, 0.5).Unit();
		left = Cross(c, P.faceHips).Unit();
		j[HpL] = j[Pelvis] + left * Hip - c * 0.04;
		j[HpR] = j[Pelvis] - left * Hip - c * 0.04;
	}

	void Legs(const V3& f, const V3& r) {
		V3* j = pose.joints;
		SolveTwoBone(j[HpL], footL, body::Thigh, body::Shin, r * 0.8 + f * 0.65, j[KnL], j[AnL]);
		SolveTwoBone(j[HpR], footR, body::Thigh, body::Shin, r + f * 0.42, j[KnR], j[AnR]);
	}

	/** Лёжа на доске, руки гребут по очереди */
	void Lying(double dt, const Surfboard& board, const V3& center, const Quat& q, const Session& session, const V3& f, const V3& u, const V3& r) {
		using namespace body;
		V3* j = prone.joints;
		paddle += ((session.phase == Phase::Paddle ? board.paddle : 0) - paddle) * (1 - std::exp(-dt / 0.15));
		stroke += dt * (2.2 + 4.6 * paddle);
		prone.faceHips = -u;
		prone.faceChest = ((u * -0.92 + f * 0.38).Unit() + r * (std::sin(stroke) * 0.12 * paddle)).Unit();
		j[Pelvis] = Deck(board, center, q, -0.24, 0, 0.12);
		Torso(prone, (f * 0.94 + u * 0.32).Unit(), u, 0.6);
		prone.faceHead = (f - u * 0.15).Unit();
		for (int k = 0; k < 2; k++) {
			const double s = k ? -1 : 1, at = stroke + (k ? Pi : 0); // левая сторона — это −r
			const V3 hand = j[ShL + k] - r * (s * 0.17) + f * (0.12 + 0.42 * std::cos(at) * paddle + 0.1 * (1 - paddle)) + u * ((-0.08 + 0.3 * std::sin(at)) * paddle - 0.2 * (1 - paddle));
			SolveTwoBone(j[ShL + k], hand, UpperArm, ForeArm, u * 0.8 - r * (s * 0.8), j[ElL + k], j[HaL + k]);
			const V3 foot = j[HpL + k] - f * 0.852 + u * (0.02 + std::sin(stroke * 1.3 + s) * 0.03 * paddle) - r * (s * 0.03);
			SolveTwoBone(j[HpL + k], foot, Thigh, Shin, -u, j[KnL + k], j[AnL + k]);
			j[ToL + k] = j[AnL + k] - f * 0.15 - u * 0.02;
			prone.sole[k] = -u;
			prone.heel[k] = 0;
			prone.wrist[k] = -0.10 + 0.22 * std::sin(at) * paddle;
			prone.curl[k] = 0.12;
		}
	}

	/** Подъём: ладони упираются в доску, таз идёт вверх, ноги проносятся под корпус */
	void MixUp(double t, const Surfboard& board, const V3& center, const Quat& q, const V3& f, const V3& u, const V3& r) {
		using namespace body;
		V3* j = pose.joints;
		const V3* o = prone.joints;
		j[Pelvis] = Mix(o[Pelvis], j[Pelvis], t) + u * (0.13 * std::sin(Pi * t));
		pose.faceHips = Mix(prone.faceHips, pose.faceHips, t).Unit();
		pose.faceChest = Mix(prone.faceChest, pose.faceChest, t).Unit();
		pose.faceHead = Mix(prone.faceHead, pose.faceHead, t).Unit();
		const V3 lying = (o[Chest] - o[Pelvis]).Unit(), standing = (body_ + r * 0.45 + f * 0.2).Unit();
		const V3 hands[2] = {j[HaL], j[HaR]};
		// Ладони держат доску, пока стопы не встанут; если рукам не достать — корпус остаётся ниже
		const double plant = Smooth(0, 0.16, t) * (1 - Smooth(0.60, 0.86, t));
		const V3 spine = Mix(lying, standing, Smooth(0.25, 1, t)).Unit(), top = Mix(u, body_, t).Unit(), palms = Deck(board, center, q, 0.22, 0, 0.05);
		Torso(pose, spine, top, 0.55);
		for (int n = 0; n < 2; n++) {
			const V3 d = (j[ShL] + j[ShR]) * 0.5 - palms;
			const double tall = Dot(d, u), flat2 = d.Len2() - tall * tall, room = std::sqrt(std::max(0.09, 0.57 * 0.57 - flat2));
			if (tall > room) { j[Pelvis] -= u * ((tall - room) * plant); Torso(pose, spine, top, 0.55); }
		}
		for (int k = 0; k < 2; k++) {
			const V3 hand = Mix(Mix(o[HaL + k], hands[k], t), Deck(board, center, q, 0.22, (k ? 1 : -1) * board.board.width * 0.36, 0.05), plant);
			SolveTwoBone(j[ShL + k], hand, UpperArm, ForeArm, u * 0.4 - f * 0.8, j[ElL + k], j[HaL + k]);
		}
		const double step = Ease((t - 0.20) / 0.45);
		footL = Mix(o[AnL], footL, step) + u * (0.16 * std::sin(Pi * step));
		footR = Mix(o[AnR], footR, step) + u * (0.08 * std::sin(Pi * step));
		const V3 toeL = Mix(j[ToL] - j[AnL], o[ToL] - o[AnL], 1 - step).Unit(), toeR = Mix(j[ToR] - j[AnR], o[ToR] - o[AnR], 1 - step).Unit();
		Legs(f, r);
		if (t < 0.20) {
			SolveTwoBone(j[HpL], footL, Thigh, Shin, -u, j[KnL], j[AnL]);
			SolveTwoBone(j[HpR], footR, Thigh, Shin, -u, j[KnR], j[AnR]);
		}
		j[ToL] = j[AnL] + toeL * Foot;
		j[ToR] = j[AnR] + toeR * Foot;
		// Стопа переворачивается через носок: сперва подъёмом к доске, потом встаёт на подошву
		for (int k = 0; k < 2; k++) {
			pose.sole[k] = u * -std::cos(Pi * step) + f * std::sin(Pi * step);
			pose.heel[k] = Mix(prone.heel[k], pose.heel[k], step);
			pose.wrist[k] = Mix(Mix(prone.wrist[k], pose.wrist[k], t), -1.25, plant);
			pose.curl[k] = Mix(Mix(prone.curl[k], pose.curl[k], t), 0.0, plant);
		}
		swingReady = false;
	}
};

/** Падение: частицы Верле, жёсткие связи, плавучесть и увлечение водой */
class Ragdoll {
public:
	double headDepth = 0;

	void Start(const Pose& pose, const V3& velocity, const V3& omega, const V3& origin) {
		time = 0;
		for (int i = 0; i < Joints; i++) {
			p[i] = pose.joints[i];
			v[i] = Cross(omega, p[i] - origin) * 0.5 + velocity + V3(rnd.Both(0.6), (rnd() - 0.3) * 1.2, rnd.Both(0.6));
		}
	}

	/** tail — точка крепления лиша; leash получает силу натяжения на доску */
	void Step(WaveModel& model, double now, double dt, const V3& tail, V3& leash) {
		time += dt;
		swirl += dt;
		for (int i = 0; i < Joints; i++) {
			const WaveSample& s = model.Sample(p[i], now, sample);
			const double deep = Clamp(-s.distance / 0.22, 0, 1);
			if (i == Head) headDepth = -s.distance;
			v[i].y -= 9.81 * dt;
			if (deep > 0) {
				const double lift = i <= ElR ? 1.75 : 1.1, calm = std::min(1.0, time), drag = 1 - std::exp(-dt * 5.5 * deep);
				v[i].y += 9.81 * dt * deep * (0.75 + (lift - 0.75) * calm);
				v[i] += V3(s.velocity.x * 0.45 - v[i].x, s.velocity.y * 0.6 - v[i].y, s.velocity.z * 0.45 - v[i].z) * drag;
				const double rough = Clamp(s.stage - 2.6, 0, 1) * 22 * dt * deep, a = swirl * 7 + i * 1.9;
				v[i] += V3(std::sin(a), std::cos(a * 1.3), std::sin(a * 0.7 + 2)) * rough;
			}
			const double speed = v[i].Len();
			if (speed > 18) v[i] *= 18 / speed;
			p[i] += v[i] * dt;
		}
		static constexpr int Links[][2] = {{Pelvis, Chest}, {Chest, Neck}, {Neck, Head}, {Chest, ShL}, {Chest, ShR}, {ShL, ShR}, {Pelvis, HpL}, {Pelvis, HpR}, {HpL, HpR}, {Pelvis, ShL}, {Pelvis, ShR},
			{HpL, ShL}, {HpR, ShR}, {HpL, ShR}, {HpR, ShL}, {ShL, ElL}, {ElL, HaL}, {ShR, ElR}, {ElR, HaR}, {HpL, KnL}, {KnL, AnL}, {AnL, ToL}, {HpR, KnR}, {KnR, AnR}, {AnR, ToR}, {Head, ShL}, {Head, ShR}, {KnL, ToL}, {KnR, ToR}};
		// Не ближе доли исходного расстояния: суставы не складываются внутрь тела
		static constexpr struct { int a, b; double k; } Apart[] = {{HaL, ShL, 0.45}, {HaR, ShR, 0.45}, {AnL, HpL, 0.45}, {AnR, HpR, 0.45}, {KnL, KnR, 0.9}, {KnL, Chest, 0.5}, {KnR, Chest, 0.5}, {HaL, Pelvis, 0.3}, {HaR, Pelvis, 0.3}, {Head, Pelvis, 0.85}};
		const V3* bind = BindPose().joints;
		for (int it = 0; it < 4; it++) {
			for (const auto& l : Links) Pull(l[0], l[1], (bind[l[0]] - bind[l[1]]).Len(), false, dt);
			for (const auto& l : Apart) Pull(l.a, l.b, (bind[l.a] - bind[l.b]).Len() * l.k, true, dt);
		}
		leash = V3();
		const V3 d = p[AnR] - tail;
		const double len = d.Len(), rope = 1.9;
		if (len > rope) {
			leash = d * (((len - rope) * 260) / len);
			const V3 shift = d * ((-(len - rope) * 0.25) / len);
			p[AnR] += shift;
			v[AnR] += shift * (0.5 / dt);
		}
	}

	void Write(Pose& out) const {
		for (int i = 0; i < Joints; i++) out.joints[i] = p[i];
		auto Face = [this](int l, int r, int top, int bottom) { const V3 n = Cross(p[l] - p[r], p[top] - p[bottom]); return n.Len2() < 1e-8 ? V3(0, 0, 1) : n.Unit(); };
		out.faceHips = Face(HpL, HpR, Chest, Pelvis);
		out.faceChest = Face(ShL, ShR, Neck, Pelvis);
		out.faceHead = out.faceChest;
		for (int k = 0; k < 2; k++) { out.sole[k] = V3(); out.heel[k] = 0; out.wrist[k] = 0.15; out.curl[k] = 0.35; }
	}
	const V3& Center() const { return p[Chest]; }

private:
	V3 p[Joints], v[Joints];
	WaveSample sample;
	Random rnd;
	double swirl = 0, time = 0;

	void Pull(int a, int b, double rest, bool onlyApart, double dt) {
		V3 d = p[b] - p[a];
		const double len = std::max(1e-5, d.Len());
		if (onlyApart && len >= rest) return;
		d *= (0.5 * (len - rest)) / len;
		p[a] += d; p[b] -= d;
		v[a] += d * (0.6 / dt); v[b] -= d * (0.6 / dt);
	}
};

} // namespace crest
