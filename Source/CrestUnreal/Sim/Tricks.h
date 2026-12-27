#pragma once
// Трюки, очки и уроки. Трюк узнаётся по настоящей траектории доски, кнопок «сделать трюк» нет.
// Перенос src/tricks/*.ts, src/config/scoring.ts и уроков из src/game/game.ts. Проверка: Tests/tricks.sh
#include "Session.h"

namespace crest {

enum class Trick { Bottom, Cutback, Lip, Floater, Tube, Air, Air180, Air360, Count, None = Count };

namespace scoring {
/** Очки за чистое исполнение при скорости 8 м/с у самого гребня и сложности 1. У трубы очки капают по ходу */
constexpr double Points[int(Trick::Count)] = {60, 150, 190, 170, 0, 320, 520, 900};
constexpr double Speed = 8, SpeedMin = 0.5, SpeedMax = 1.8;
/** Близость к обрушению: падает в e раз на стольких высотах волны, но не ниже Floor */
constexpr double Reach = 6, Floor = 0.3;
/** Каждый повтор трюка дешевле предыдущего */
constexpr double Repeat = 0.6, RepeatMin = 0.15;
constexpr double Flow = 22, Tube = 90, TubeGrowth = 55, TubeLimit = 4; // ставка растёт первые 4 секунды
inline double Difficulty(double height) { return 2.4 * std::sqrt(height / 9); }
}
namespace detect {
constexpr double TurnOn = 0.55, TurnOff = 0.25, BottomAngle = 0.6, LipAngle = 0.6, CutbackAngle = 1, Low = 0.42, High = 0.68, CutbackHeading = 0.8;
constexpr double FloaterTime = 0.55, TubeTime = 0.5, TubeGap = 0.4, AirTime = 0.32, Landing = 0.35, Ignore = 0.5;
}

class TrickDetector {
public:
	/** Что получилось на этом шаге; quality — чистота и размах, около 1 */
	struct Found { Trick id; double quality; };
	bool flying = false;

	void Reset() { *this = TrickDetector(); }

	/** u — место доски на профиле волны; возвращает трюки шага */
	const std::vector<Found>& Update(double dt, const Surfboard& b, const Session& s, double u) {
		found.clear();
		if (s.phase != Phase::Ride) { flying = ready = false; rate = turn = angle = floater = tube = outside = air = spin = landed = flight = 0; return found; }
		// Курс: 0 — вдоль гребня по ходу, плюс — к берегу, минус — на гребень
		const double now = std::atan2(b.forward.x, s.side * b.forward.z);
		if (!ready) { ready = true; heading = now; return found; }
		double d = now - heading;
		if (d > Pi) d -= 2 * Pi; else if (d < -Pi) d += 2 * Pi;
		heading = now;
		if (s.rideTime < detect::Ignore) return found; // ещё подъём, а не трюки

		if (b.airTime > 0) {
			air += dt;
			spin += b.omega.y * dt;
			flying = air > detect::AirTime;
			turn = angle = rate = 0;
		} else {
			if (flying) { landed = detect::Landing; flight = air; }
			else if (landed <= 0) spin = 0;
			flying = false;
			air = 0;
			Turning(dt, d, s);
		}
		if (landed > 0 && b.airTime == 0 && (landed -= dt) <= 0) {
			const double turned = std::abs(spin);
			Add(turned > 5.2 ? Trick::Air360 : turned > 2.4 ? Trick::Air180 : Trick::Air, std::min(1.8, 0.5 + flight));
			spin = 0;
		}
		// Флоатер: доска едет по губе или по верху обрушения
		if (b.airTime == 0 && s.stage > 2.2 && s.heightOnWave > 0.72 && u > wave::UCrest - 1.5 && u < wave::UTip + 0.5) floater += dt;
		else {
			if (floater > detect::FloaterTime) Add(Trick::Floater, std::min(1.8, 0.5 + floater * 0.7));
			floater = 0;
		}
		if (s.inTube) { tube += dt; outside = 0; }
		else if (tube > 0 && (outside += dt) > detect::TubeGap) { // короткий просвет не прерывает проезд
			if (tube > detect::TubeTime) Add(Trick::Tube, tube);
			tube = outside = 0;
		}
		return found;
	}

private:
	std::vector<Found> found;
	double heading = 0, rate = 0, turn = 0, angle = 0, startHeight = 0, topHeight = 0, floater = 0, tube = 0, outside = 0, air = 0, spin = 0, landed = 0, flight = 0;
	bool ready = false;

	void Add(Trick id, double quality) { found.push_back({id, quality}); }

	void Turning(double dt, double d, const Session& s) {
		rate += (d / dt - rate) * (1 - std::exp(-dt / 0.07));
		const double sign = rate > 0 ? 1 : rate < 0 ? -1 : 0;
		if (turn != 0 && (sign != turn || std::abs(rate) < detect::TurnOff)) { Judge(); turn = 0; }
		if (turn == 0 && std::abs(rate) > detect::TurnOn) { turn = sign; angle = 0; startHeight = topHeight = s.heightOnWave; }
		if (turn != 0) { angle += std::abs(d); topHeight = std::max(topHeight, s.heightOnWave); }
	}

	void Judge() {
		using namespace detect;
		auto size = [&](double least) { return std::min(1.7, 0.6 + 0.6 * (angle - least)); };
		if (turn < 0) { if (angle > BottomAngle && startHeight < Low) Add(Trick::Bottom, size(BottomAngle)); }
		else if (topHeight > High && angle > LipAngle) Add(Trick::Lip, size(LipAngle));
		else if (angle > CutbackAngle && heading > CutbackHeading) Add(Trick::Cutback, size(CutbackAngle));
	}
};

/** Очки = сложность × скорость × близость к обрушению; повторы дешевле, труба дорожает с каждой секундой */
class Score {
public:
	double total = 0, tubeTime = 0, topSpeed = 0, bestPoints = 0;
	Trick best = Trick::None;
	int tricks = 0;
	/** Надбавка за погоду */
	double bonus = 1;

	void Reset() { *this = Score(); }

	void Ride(double dt, double speed, double gap, double height, bool inTube) {
		using namespace scoring;
		const double near = std::max(Floor, std::exp(-std::max(0.0, gap) / (Reach * height)));
		factor = Difficulty(height) * bonus * Clamp(speed / Speed, SpeedMin, SpeedMax) * near;
		topSpeed = std::max(topSpeed, speed);
		total += Flow * factor * dt;
		if (!inTube) return;
		const double p = (Tube + TubeGrowth * std::min(tubeRun, TubeLimit)) * factor * dt;
		tubeRun += dt; tubeTime += dt; tubePoints += p; total += p;
	}

	double Add(Trick id, double quality) {
		double points;
		if (id == Trick::Tube) { points = tubePoints; tubePoints = tubeRun = 0; } // уже начислены по ходу
		else {
			points = scoring::Points[int(id)] * quality * factor * std::max(scoring::RepeatMin, std::pow(scoring::Repeat, count[int(id)]++));
			total += points;
		}
		tricks++;
		if (points > bestPoints) { bestPoints = points; best = id; }
		return points;
	}

	/** Конец заезда: незакрытая труба тоже идёт в лучший трюк */
	void Close() { if (tubeRun > detect::TubeTime) Add(Trick::Tube, tubeRun); tubePoints = tubeRun = 0; }

private:
	double factor = 0, tubePoints = 0, tubeRun = 0;
	int count[int(Trick::Count)] = {};
};

enum class Lesson { Paddle, Stand, Climb, Drop, Pump, Crouch, Done };

/** Уроки по порядку. Упал — урок остаётся тем же, времени сколько угодно */
class Tutor {
public:
	Lesson lesson = Lesson::Paddle;
	void Reset() { *this = Tutor(); }
	/** true — приём освоен на этом шаге */
	bool Update(double dt, const Session& s, const Commands& c) {
		const Lesson old = lesson;
		if (lesson == Lesson::Paddle && s.canStand) Next();
		if (s.phase == Phase::Ride) {
			if (lesson <= Lesson::Stand) { lesson = Lesson::Climb; held = 0; }
			else if (s.rideTime > 0.8) switch (lesson) {
			case Lesson::Climb:
				if (c.lean * s.side > 0.4) held += dt;
				if (held > 0.25 && s.heightOnWave > 0.5) Next();
				break;
			case Lesson::Drop:
				if (c.lean * s.side < -0.4) held += dt;
				if (held > 0.2 && s.heightOnWave < 0.36) Next();
				break;
			case Lesson::Pump:
				if (pressed && !c.action) pumps++;
				pressed = c.action;
				if (pumps >= 2) Next();
				break;
			case Lesson::Crouch:
				held = c.crouch ? held + dt : 0;
				if (held > 1) Next();
				break;
			default: break;
			}
		}
		return lesson != old;
	}
private:
	double held = 0;
	int pumps = 0;
	bool pressed = false;
	void Next() { lesson = Lesson(int(lesson) + 1); held = 0; pumps = 0; pressed = false; }
};

} // namespace crest
