#pragma once
// Поза физического сёрфера (18 суставов) → кости настоящего тела. Физика об этом слое не знает.
#include "Body.h"
#include "HumanRest.h"

namespace crest {

class Human {
public:
	struct Joint3 { Quat turn; V3 at; }; // поворот от исходной стойки и место начала кости
	Joint3 bones[human::BoneCount];

	void Reset() { bFresh = true; }

	/** level — «верх» для ладоней (вода), curl — насколько сжаты пальцы */
	void Solve(const Pose& p, double dt, const V3& level) {
		using namespace human;
		const V3* j = p.joints;
		const V3 mid = (j[HpL] + j[HpR]) * 0.5, spine = (j[crest::Chest] - j[crest::Pelvis]).Unit();
		// Таз смотрит вдоль бёдер, грудь — вдоль плеч: между ними позвоночник гнётся плавно
		const V3 hipUp = ((j[crest::Pelvis] - mid).Unit() + spine * 0.25).Unit();
		const Quat qp = Frame(hipUp, j[HpL] - j[HpR]), qc = Frame((spine * 1.25 - hipUp * 0.25).Unit(), j[ShL] - j[ShR]);
		const V3 restMid = (Rest[ThighLA] + Rest[ThighRA]) * 0.5;
		V3 at = mid + qp.Rotate(Rest[human::Pelvis] - restMid);

		// Ноги короче, чем просит поза, — таз опускается, стопы остаются на доске
		Quat foot[2], toes[2];
		V3 ankle[2];
		for (int k = 0; k < 2; k++) Sole(p, k, foot[k], toes[k], ankle[k]);
		const double reach = (Leg(0, 0) + Leg(0, 1)) * 0.992;
		for (int it = 0; it < 4; it++) for (int k = 0; k < 2; k++) {
			const V3 d = ankle[k] - (at + qp.Rotate(Rest[k ? ThighRA : ThighLA] - Rest[human::Pelvis]));
			const double over = d.Len() - reach;
			if (over > 0) at += d.Unit() * std::min(over, 0.12);
		}
		Put(human::Pelvis, qp, at);
		const int chain[] = {Belly, Ribs, human::Chest};
		int from = human::Pelvis;
		for (int i = 0; i < 3; i++) { Child(chain[i], from, Quat::Slerp(qp, qc, (i + 1) / 3.0)); from = chain[i]; }

		// Голова: взгляд не дальше 75° от груди, шея делит поворот
		const V3 crown = (j[crest::Head] - j[crest::Neck]).Unit();
		Quat qh = Frame(crown, Cross(crown, p.faceHead));
		const double off = 2 * std::acos(std::min(1.0, std::abs((qc.Conj() * qh).w)));
		if (off > 1.3) qh = Quat::Slerp(qc, qh, 1.3 / off);
		Child(human::Neck, human::Chest, Quat::Slerp(qc, qh, 0.45));
		Child(human::Head, human::Neck, qh);

		for (int k = 0; k < 2; k++) Arm(p, k, qc, dt, level);
		for (int k = 0; k < 2; k++) {
			const int s = k ? ThighRA : ThighLA;
			const V3 hip = at + qp.Rotate(Rest[s] - Rest[human::Pelvis]);
			Limb(k, s, hip, ankle[k], j[KnL + k], qp, V3(1, 0, 0), foot[k], 0.5, side[2 + k], dt);
			const int f = k ? FootR : FootL, t = k ? ToesR : ToesL;
			Put(f, foot[k], end);
			Child(t, f, toes[k]);
		}
		bFresh = false;
	}

private:
	bool bFresh = true;
	V3 side[4], end;

	static Quat Frame(const V3& up, const V3& left) {
		const V3 y = up.Unit(), z = Cross(left, y).Unit();
		return Quat::Basis(Cross(y, z), y, z);
	}
	static Quat Between(const V3& a, const V3& b) {
		const V3 c = Cross(a, b);
		const double w = 1 + Dot(a, b);
		if (w < 1e-5) return Quat::Axis(Cross(a, std::abs(a.x) < 0.8 ? V3(1, 0, 0) : V3(0, 1, 0)).Unit(), Pi);
		return Quat(c.x, c.y, c.z, w).Unit();
	}
	static Quat Hinge(const V3& along, const V3& axis) {
		const V3 y = along.Unit(), x = (axis - y * Dot(axis, y)).Unit();
		return Quat::Basis(x, y, Cross(x, y));
	}
	/** Угол скручивания поворота q вокруг оси a */
	static double Twist(const Quat& q, const V3& a) {
		double t = 2 * std::atan2(Dot(V3(q.x, q.y, q.z), a), q.w);
		return t > Pi ? t - 2 * Pi : t < -Pi ? t + 2 * Pi : t;
	}
	void Put(int b, const Quat& q, const V3& at) { bones[b] = {q, at}; }
	void Child(int b, int parent, const Quat& q) { Put(b, q, bones[parent].at + bones[parent].turn.Rotate(human::Rest[b] - human::Rest[parent])); }

	/** Начало, сустав и конец руки (s = Upper) или ноги (s = Thigh) в исходной стойке */
	static void RestOf(int k, int s, V3& a, V3& b, V3& c) {
		using namespace human;
		const bool arm = s == UpperLA || s == UpperRA;
		a = Rest[s];
		b = Rest[s + 3];
		c = Rest[arm ? (k ? HandR : HandL) : (k ? FootR : FootL)];
	}
	static double Leg(int k, int part) { V3 a, b, c; RestOf(k, k ? human::ThighRA : human::ThighLA, a, b, c); return part ? (c - b).Len() : (b - a).Len(); }

	void Sole(const Pose& p, int k, Quat& foot, Quat& toes, V3& ankle) const {
		using namespace human;
		const V3 an = p.joints[AnL + k], to = (p.joints[ToL + k] - an).Unit();
		V3 up = p.sole[k];
		if (up.Len2() < 0.5) up = p.joints[KnL + k] - an;
		if (Cross(up, to).Len2() < 1e-4) up = V3(0, 1, 0.01);
		const V3 ra = Rest[k ? FootR : FootL], rb = Rest[k ? ToesR : ToesL];
		const V3 flat = V3(rb.x - ra.x, 0, rb.z - ra.z).Unit(), rest = (flat * body::Foot + V3(0, -0.06, 0)).Unit();
		toes = Hinge(to, Cross(up, to)) * Hinge(rest, Cross(V3(0, 1, 0), rest)).Conj();
		// Пятка приподнимается вокруг подушечки стопы
		const V3 axis = toes.Rotate(Cross(V3(0, 1, 0), flat).Unit());
		foot = Quat::Axis(axis, p.heel[k]) * toes;
		ankle = an + toes.Rotate(rb - ra) + foot.Rotate(ra - rb);
	}

	/** Две кости с общим сгибом; каждая — три части, делящие скручивание. tip — поворот кисти или стопы */
	void Limb(int k, int s, const V3& root, const V3& target, const V3& joint, const Quat& parent, const V3& restAxis, const Quat& tip, double follow, V3& bend, double dt) {
		V3 a, b, c, mid;
		RestOf(k, s, a, b, c);
		const V3 line = (target - root).Unit();
		V3 pole = joint - root;
		pole -= line * Dot(pole, line);
		const double sure = pole.Len();
		if (sure > 1e-5) pole = pole / sure;
		// Почти прямая рука или нога: направление сгиба берём с прошлого кадра, чтобы сустав не прыгал
		if (bFresh || bend.Len2() < 0.5) bend = sure > 1e-5 ? pole : parent.Rotate(V3(0, 0, 1));
		else if (sure > 1e-5) {
			const V3 next = bend + (pole - bend) * ((1 - std::exp(-dt / 0.05)) * Clamp(sure / 0.05, 0.05, 1));
			bend = next.Len2() > 1e-4 ? next.Unit() : pole;
		}
		SolveTwoBone(root, target, (b - a).Len(), (c - b).Len(), bend, mid, end);
		const V3 axis = Cross(bend - line * Dot(bend, line), line).Unit(), up = (mid - root).Unit(), low = (end - mid).Unit(), ru = (b - a).Unit(), rl = (c - b).Unit();
		const Quat full = Hinge(up, axis) * Hinge(ru, restAxis).Conj(), swing = Between(parent.Rotate(ru), up) * parent, lower = Hinge(low, axis) * Hinge(rl, restAxis).Conj();
		const double roll = Clamp(Twist(tip * lower.Conj(), low), -1.5, 1.5) * follow;
		for (int i = 0; i < 3; i++) {
			Put(s + i, Quat::Slerp(swing, full, i / 2.0), root);
			Put(s + 3 + i, Quat::Axis(low, roll * i / 2) * lower, mid);
		}
	}

	void Arm(const Pose& p, int k, const Quat& qc, double dt, const V3& level) {
		using namespace human;
		const int clav = k ? ClavR : ClavL, s = k ? UpperRA : UpperLA, hand = k ? HandR : HandL, fing = k ? FingR : FingL;
		const V3 target = p.joints[HaL + k];
		V3 a, b, c;
		RestOf(k, s, a, b, c);
		// Ключица и лопатка идут за рукой примерно на четверть
		const V3 rest = (b - a).Unit(), want = qc.Conj().Rotate((p.joints[ElL + k] - p.joints[ShL + k]).Unit());
		Child(clav, human::Chest, qc * Quat::Slerp(Quat(), Between(rest, want), 0.24));
		const V3 root = bones[clav].at + bones[clav].turn.Rotate(a - Rest[clav]), restAxis = Cross(b - a, c - b).Unit();
		Limb(k, s, root, target, p.joints[ElL + k], bones[clav].turn, restAxis, bones[s + 3].turn, 0, side[k], dt);
		// Ладонь поворачивается к воде, насколько позволяет предплечье
		const Quat fore = bones[s + 3].turn;
		const V3 mid = bones[s + 3].at, low = (end - mid).Unit(), palm = fore.Rotate(PalmIn[k]);
		const V3 down = -level - low * Dot(-level, low), now = palm - low * Dot(palm, low);
		double roll = 0;
		if (down.Len() > 0.15 && now.Len() > 0.05) roll = Clamp(std::atan2(Dot(Cross(now, down), low), Dot(now, down)), -1.25, 1.25) * 0.8 * Smooth(0.15, 0.6, down.Len());
		if (bFresh) turn[k] = roll;
		turn[k] += (roll - turn[k]) * (1 - std::exp(-dt / 0.10));
		for (int i = 0; i < 3; i++) Put(s + 3 + i, Quat::Axis(low, turn[k] * i / 2) * fore, mid);
		Quat q = Quat::Axis(low, turn[k]) * fore;
		const V3 fingers = q.Rotate((Knuckles[k] - Rest[hand]).Unit()), in = q.Rotate(PalmIn[k]), hinge = Cross(fingers, in).Unit(); // плюс — к ладони
		q = Quat::Axis(hinge, p.wrist[k]) * q;
		Put(hand, q, end);
		Child(fing, hand, Quat::Axis(hinge, p.curl[k]) * q);
	}
	double turn[2] = {0, 0};
};

} // namespace crest
