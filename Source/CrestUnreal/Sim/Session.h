#pragma once
// Один заезд: гребля → подъём → езда → конец. Перенос src/game/session.ts и src/physics/autopilot.ts.
#include "Board.h"

namespace crest {

enum class Phase { Paddle, Popup, Ride, Fall, Done };
enum class EndReason { None, Lip, Nose, Balance, Impact, Lost, Missed, Exit, Finish };

struct Commands { double lean = 0, trim = 0; bool action = false, crouch = false, pressed = false; };

namespace ride {
constexpr double Arrival = 5, TakeoffAhead = 6, TakeoffLead = 3, CatchSpeed = 0.72, BigCatch = 0.95, BigFrom = 3, BigTo = 6, PopupTime = 0.55, PopupAssist = 0.45, PopupAssistTime = 2.2;
constexpr double DropTrim = 0.45, DropTime = 1.6, CrashLoad = 9, CrashUp = 0.12, HeadDepth = 0.12, NoseTime = 0.16, LostSpeed = 2.4, LostTime = 0.7, HeadHigh = 1.5, HeadLow = 0.78, FallTime = 3;
}
namespace skill {
constexpr double Entry = 0.75, PopupLean = 0.55, Climb = 0.55, ClimbSoft = 0.4, CrestTime = 0.3, Crest = 0.95, CrestSoft = 0.25, Dive = 0.95, DiveSoft = 0.4, Nose = 1.1, Drop = 0.3, Tip = 1.28, TipSoft = 0.25;
}

class Session {
public:
	Phase phase = Phase::Paddle;
	EndReason reason = EndReason::None;
	double side = 1, time = 0, phaseTime = 0, rideTime = 0;
	bool canStand = false, inTube = false;
	double tubeBlend = 0;
	/** До фронта обрушения вдоль гребня, м; стадия; место поперёк волны и высота, доли H */
	double gap = 0, stage = 0, across = 0, heightOnWave = 0;
	V3 head;

	Session(WaveModel& m, Surfboard& b) : model(m), board(b) {}

	/** Готовит заезд; возвращает время симуляции, с которого он начинается */
	double Start(double toSide) {
		WaveModel& m = model;
		const double H = m.params.height;
		side = toSide;
		phase = Phase::Paddle;
		reason = EndReason::None;
		time = phaseTime = rideTime = lowTime = noseTime = hitTime = overTime = tubeBlend = 0;
		canStand = inTube = false;
		const double meet = (m.timeline.Breaks() ? m.timeline.breakTime : 12) + 0.6, begin = std::max(0.0, meet - ride::Arrival);
		m.SetTime(meet);
		const double x = m.state.crestX + 1.4 * H - 11.5, z = side * (m.state.reach + ride::TakeoffAhead * H + ride::TakeoffLead * m.params.peelSpeed);
		m.SetTime(begin);
		m.Sample({x, 0, z}, begin, sample);
		const V3 dir(1, 0, side * skill::Entry);
		board.Place(sample.point, sample.normal, dir, dir.Unit());
		board.stance = 0;
		board.extraAssist = 0;
		Locate(begin);
		return begin;
	}

	void Fall(EndReason why) {
		if (phase == Phase::Fall || phase == Phase::Done) return;
		SetPhase(Phase::Fall, why);
		board.loose = true;
		inTube = false;
	}
	void Finish(EndReason why) { if (phase != Phase::Done) SetPhase(Phase::Done, why); }

	/** Перед шагом физики: команды игрока → доска */
	void Control(const Commands& c) {
		Surfboard& b = board;
		if (phase == Phase::Fall || phase == Phase::Done) { b.lean = b.trim = b.paddle = b.hand = b.crouch = 0; return; }
		const double firm = phase == Phase::Popup ? 0.35 : 1, help = Clamp(b.tuning.assist * 2, 0, 1);
		b.lean = Steer(c.lean, help, c.action) * firm;
		if (phase == Phase::Popup) b.lean = Clamp(b.lean + help * skill::PopupLean * side, -1, 1);
		const double drop = phase == Phase::Popup ? phaseTime / ride::PopupTime : phase == Phase::Ride ? 1 - phaseTime / ride::DropTime : 0;
		b.trim = Clamp(c.trim * firm - ride::DropTrim * Clamp(drop, 0, 1) - help * b.stance * (skill::Nose * b.noseBuried + skill::Drop * Clamp(-b.velocity.y / model.params.height, 0, 1.3)), -1, 1);
		if (phase == Phase::Paddle) {
			b.paddle = c.action ? 1 : 0;
			b.crouch = b.hand = 0;
			if (c.pressed && canStand) SetPhase(Phase::Popup);
		} else {
			b.paddle = 0;
			b.crouch = phase == Phase::Popup ? 0.6 : c.crouch ? 1 : c.action ? 0.9 : 0;
			b.hand = phase == Phase::Ride && c.crouch ? 1 : 0;
		}
	}

	/** После шага физики */
	void Update(double now, double dt) {
		WaveModel& m = model;
		Surfboard& b = board;
		time += dt;
		phaseTime += dt;
		Locate(now);
		if (phase == Phase::Paddle) {
			const double need = ride::CatchSpeed + (ride::BigCatch - ride::CatchSpeed) * Clamp((m.params.height - ride::BigFrom) / (ride::BigTo - ride::BigFrom), 0, 1);
			canStand = b.velocity.x > need * m.state.speed && across > 0.25 && across < 3.5 && b.wetted > 0;
			if (across < -2.2) Finish(EndReason::Missed);
			else if (Dot(b.up, b.surfaceNormal) < 0 && b.wetted > 0.3) Fall(EndReason::Nose);
			return;
		}
		if (phase == Phase::Popup) {
			const double t = Clamp(phaseTime / ride::PopupTime, 0, 1);
			b.stance = t * t * (3 - 2 * t);
			b.extraAssist = ride::PopupAssist;
			if (t >= 1) SetPhase(Phase::Ride);
		}
		if (phase == Phase::Ride) {
			rideTime += dt;
			b.extraAssist = ride::PopupAssist * Clamp(1 - (phaseTime - ride::PopupAssistTime) / 1.5, 0, 1);
		}
		if (phase == Phase::Popup || phase == Phase::Ride) Watch(now, dt);
		else if (phase == Phase::Fall && phaseTime > ride::FallTime) Finish(reason);
	}

private:
	WaveModel& model;
	Surfboard& board;
	WaveSample sample;
	double lowTime = 0, noseTime = 0, hitTime = 0, overTime = 0;

	void SetPhase(Phase p, EndReason why = EndReason::None) { phase = p; phaseTime = 0; if (why != EndReason::None) reason = why; }

	void Locate(double now) {
		const double H = model.params.height;
		const Surfboard& b = board;
		model.SetTime(now);
		gap = side * b.position.z - model.PeelZ(1);
		across = (b.position.x - model.state.crestX) / H;
		heightOnWave = b.position.y / H;
		stage = model.StageAt(b.position.z);
		const double low = std::max(b.crouch, b.hand), h = b.stance * (ride::HeadHigh + (ride::HeadLow - ride::HeadHigh) * low) + (1 - b.stance) * 0.25;
		V3 body = b.up * 0.4 + b.surfaceNormal * 0.35;
		body.y += 0.25;
		head = b.position + body.Unit() * h;
	}

	/** Опыт сёрфера: у предела набора высоты или курса к берегу слишком резкая команда смягчается */
	double Steer(double lean, double help, bool launch) const {
		const Surfboard& b = board;
		const double want = lean * side;
		if (help <= 0 || want == 0 || phase != Phase::Ride) return lean;
		double k;
		if (want > 0) {
			const double climb = std::atan2(b.velocity.x - model.state.speed, std::max(0.5, b.velocity.z * side)), H = model.params.height;
			k = (climb + skill::Climb * Clamp(std::sqrt(H / 2.5), 0.6, 1.1)) / skill::ClimbSoft;
			if (!launch) k = std::min(k, (skill::Crest - heightOnWave - (skill::CrestTime * b.velocity.y) / H) / skill::CrestSoft);
		} else k = (skill::Dive - std::atan2(b.forward.x, b.forward.z * side)) / skill::DiveSoft;
		if (b.Roll() * lean > 0) k = std::min(k, (skill::Tip - std::abs(b.Roll())) / skill::TipSoft);
		return lean * (1 + (Clamp(k, -0.5, 1) - 1) * help);
	}

	/** Условия падения и конца заезда читаются из физики */
	void Watch(double now, double dt) {
		using namespace wave;
		const Surfboard& b = board;
		const WaveSample& s = model.Sample(head, now, sample);
		const bool headWet = s.distance < -ride::HeadDepth;
		hitTime = headWet && b.sunk < 0.4 ? hitTime + dt : 0;
		const bool roof = s.u > UTip - 0.5 && s.u < UTip + 4 && s.normal.y < 0.15;
		inTube = stage > 2.35 && stage < 3.7 && !headWet && heightOnWave < 0.85 && (roof || (s.u > UTip - 0.5 && across < 1.7 && stage > 2.6)) && b.wetted > 0;
		tubeBlend += ((inTube ? 1 : 0) - tubeBlend) * (1 - std::exp(-dt / 0.25));
		const double upright = Dot(b.up, b.surfaceNormal);
		overTime = b.wetted > 0.15 && upright < ride::CrashUp ? overTime + dt : 0;
		noseTime = b.noseBuried > 0.55 && b.waterSpeed > 3 ? noseTime + dt : 0;
		const bool slow = b.waterSpeed < ride::LostSpeed || b.sunk > 0.45;
		lowTime = slow && b.airTime == 0 ? lowTime + dt : 0;
		if (hitTime > 0.07) Fall(EndReason::Lip);
		else if (noseTime > ride::NoseTime) Fall(EndReason::Nose);
		else if (overTime > 0.05) Fall(EndReason::Balance);
		else if (b.load > ride::CrashLoad && upright < 0.8) Fall(EndReason::Impact);
		else if (lowTime > ride::LostTime) Finish(EndReason::Lost);
		else if (across < -2.6 && b.airTime == 0) Finish(EndReason::Exit);
		else if (model.state.height < 0.4 * model.params.height) Finish(EndReason::Finish);
	}
};

/** Проверочный сёрфер: те же команды, что у человека, никаких добавочных сил */
class DemoRider {
public:
	double height = 0.38, ahead = 2, limit = 1;
	void Reset() { ready = hands = 0; }
	void Drive(double dt, const Surfboard& b, const WaveModel& m, const Session& s, Commands& c) {
		if (s.canStand) ready += dt;
		c.lean = c.trim = 0;
		c.action = s.phase == Phase::Paddle || s.stage > 2.3;
		c.crouch = s.phase == Phase::Ride && s.rideTime > 2 && s.gap > ahead * m.params.height + 1;
		c.pressed = ready > 0.2;
		if (s.phase != Phase::Popup && s.phase != Phase::Ride) return;
		limit = s.rideTime < 0.4 ? 0.3 : 1;
		const double H = m.params.height, wave = m.state.speed, y = b.position.y / H;
		const V3& v = b.velocity;
		const double gap = (s.side * b.position.z - m.PeelZ(1)) / H - ahead, target = height - Clamp(gap * 0.05, -0.12, 0.12), speed = std::hypot(v.x, v.z);
		const double vx = Clamp(wave - 4.5 * (target - y) - 0.6 * v.y, 0.3 * wave, 1.6 * wave), vz = std::sqrt(std::max(speed * speed - vx * vx, (0.35 * speed) * (0.35 * speed)));
		const V3 want = V3(vx, 0, s.side * vz).Unit();
		const double turn = Dot(want, b.right) / std::max(0.3, std::hypot(b.right.x, b.right.z)), course = turn - Dot(v, b.right) / std::max(1.0, speed);
		hands += (Clamp(2.4 * course + 0.25 * b.omega.y, -limit, limit) - hands) * 0.055;
		c.lean = hands;
		c.trim = Clamp(-0.25 * gap, -0.5, 0.6);
	}
private:
	double ready = 0, hands = 0;
};

} // namespace crest
