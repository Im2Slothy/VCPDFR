// The guided first shift: five short lessons with a training officer beside you, each done by doing it for real. What there is
// to do, what counts as doing it well, and what it earns. Nothing of the game in here (third-eye/tests/career_test.cpp).
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace trainingrules
{
constexpr const char *kFirst = "Dana", *kLast = "Whitlock";
enum class Lesson
{
  Car,
  Stop,
  Call,
  Scene,
  Arrest,
  Count
};
constexpr int kLessons = int(Lesson::Count);
enum Task // the last one of a lesson ends it: the others only count for doing it well, so nobody gets stuck
{
  InCar,
  Lights,
  Pulled,
  Plate,
  Asked,
  Ended,
  Taken,
  There,
  Done,
  AtScene,
  FoundOne,
  FoundBoth,
  Cuffed,
  Rights,
  Searched,
  Jailed,
  kTasks
};
struct TaskInfo
{
  Lesson lesson;
  const char* what;
};
inline const TaskInfo& task(int t)
{
  static const TaskInfo kList[] = {{Lesson::Car, "Get in your patrol car"},
                                   {Lesson::Car, "Put the lights and siren on"},
                                   {Lesson::Stop, "Pull somebody over"},
                                   {Lesson::Stop, "Run the plate before you walk up"},
                                   {Lesson::Stop, "Ask for their license"},
                                   {Lesson::Stop, "Decide: a ticket or a warning"},
                                   {Lesson::Call, "Take a call"},
                                   {Lesson::Call, "Get there"},
                                   {Lesson::Call, "Deal with it, then code 4"},
                                   {Lesson::Scene, "Walk to the practice scene"},
                                   {Lesson::Scene, "Find a shell casing and bag it"},
                                   {Lesson::Scene, "Find the other one"},
                                   {Lesson::Arrest, "Stop them and put the cuffs on"},
                                   {Lesson::Arrest, "Read them their rights"},
                                   {Lesson::Arrest, "Search them"},
                                   {Lesson::Arrest, "Take them in, or call transport"}};
  static_assert(sizeof(kList) / sizeof(kList[0]) == size_t(kTasks), "one row for each task");
  return kList[std::max(0, std::min(int(kTasks) - 1, t))];
}
inline const char* title(Lesson l)
{
  static const char* const kNames[] = {"Your car", "A traffic stop", "A call", "A scene", "An arrest"};
  return kNames[std::max(0, std::min(kLessons - 1, int(l)))];
}
inline int first(Lesson l)
{
  for (int t = 0; t < kTasks; ++t)
    if (task(t).lesson == l)
      return t;
  return 0;
}
inline int last(Lesson l)
{
  int out = 0;
  for (int t = 0; t < kTasks; ++t)
    if (task(t).lesson == l)
      out = t;
  return out;
}

// What the game shows right now.
struct Seen
{
  double now = 0;
  bool inCar = false, lights = false, pulled = false, plate = false, asked = false, onCall = false, there = false;
  bool atScene = false, cuffed = false, rights = false, searched = false;
  bool nobody = false;                   // nobody is stopped, in cuffs or running: whoever it was is on their way
  int papers = 0, calls = 0, jailed = 0; // this shift's counts: tickets and warnings, calls closed, people booked
  int left = -1;                         // shell casings still lying there (-1: none have been laid)
};
struct Progress
{
  int lesson = 0;
  uint32_t did = 0;  // tasks, a bit each
  int well = 0;      // lessons done the way they should be, a bit each
  double began = 0;  // this lesson
  int papers = -1, calls = -1, jailed = -1; // the counts as this lesson began
  double taken = 0;
  bool has(int t) const { return (did >> t) & 1; }
  bool over() const { return lesson >= kLessons; }
};
constexpr double kQuick = 240.0; // s to a call: well driven
inline void begin(Progress& p, const Seen& s)
{
  p.began = s.now, p.papers = s.papers, p.calls = s.calls, p.jailed = s.jailed, p.taken = 0;
  if (!p.over())
    for (int t = first(Lesson(p.lesson)); t <= last(Lesson(p.lesson)); ++t)
      p.did &= ~(1u << t);
}
inline bool didWell(const Progress& p)
{
  switch (Lesson(p.lesson))
  {
  case Lesson::Car: return true;
  case Lesson::Stop: return p.has(Plate) && p.has(Asked);
  case Lesson::Call: return p.has(There);
  case Lesson::Scene: return p.has(FoundOne);
  case Lesson::Arrest: return p.has(Rights) && p.has(Searched);
  default: return false;
  }
}
// Looks at what you're doing. Returns the tasks that are done now and weren't (bits). The lesson is over with its last task.
inline uint32_t look(Progress& p, const Seen& s)
{
  if (p.over())
    return 0;
  const uint32_t was = p.did;
  const auto tick = [&](int t, bool yes) {
    if (yes)
      p.did |= 1u << t;
  };
  switch (Lesson(p.lesson))
  {
  case Lesson::Car:
    tick(InCar, s.inCar);
    tick(Lights, s.inCar && s.lights);
    break;
  case Lesson::Stop:
    tick(Pulled, s.pulled);
    if (p.has(Pulled))
    {
      tick(Plate, s.plate && (s.papers == p.papers));
      tick(Asked, s.asked);
      tick(Ended, s.papers > p.papers || s.jailed > p.jailed || (s.nobody && !s.pulled));
    }
    break;
  case Lesson::Call:
    if (s.onCall && !p.has(Taken))
      p.taken = s.now;
    tick(Taken, s.onCall);
    if (p.has(Taken) && !p.has(Done))
      tick(There, s.there);
    tick(Done, s.calls > p.calls);
    break;
  case Lesson::Scene:
    tick(AtScene, s.atScene);
    if (s.left >= 0)
      tick(FoundOne, s.left <= 1), tick(FoundBoth, s.left == 0);
    break;
  case Lesson::Arrest:
    tick(Cuffed, s.cuffed);
    if (p.has(Cuffed))
      tick(Rights, s.rights), tick(Searched, s.searched);
    tick(Jailed, s.jailed > p.jailed);
    break;
  default: break;
  }
  return p.did & ~was;
}
inline bool lessonDone(const Progress& p) { return !p.over() && p.has(last(Lesson(p.lesson))); }
inline void advance(Progress& p, bool skipped)
{
  if (p.over())
    return;
  if (!skipped && didWell(p))
    p.well |= 1 << p.lesson;
  ++p.lesson;
}
inline int wellDone(const Progress& p)
{
  int n = 0;
  for (int i = 0; i < kLessons; ++i)
    n += (p.well >> i) & 1;
  return n;
}
// Career points at the end.
constexpr int kPassed = 75, kEach = 10;
inline int points(const Progress& p) { return kPassed + kEach * wellDone(p); }
inline const char* verdict(const Progress& p)
{
  const int n = wellDone(p);
  return n >= kLessons ? "Passed with honors" : n >= 3 ? "Passed" : "Passed, just";
}

// ---- What the training officer says ----
struct Talk
{
  const char* intro;  // the lesson begins
  const char* why;    // and why it matters
  const char* well;   // done the way it should be
  const char* almost; // done, but
};
inline const Talk& talk(Lesson l)
{
  static const Talk kList[] = {
      {"Morning. I'm Sergeant Whitlock, I'll ride with you today. Take us to your car, and drive when you're ready.",
       "Now the lights and the siren. People need to see you and hear you before you're next to them.",
       "Good. When it's quiet, leave them off. When it isn't, you'll be glad you know where the switch is.", "Good."},
      {"Let's do a traffic stop. Pick a car, stay right behind it, and light it up.",
       "Run the plate before you get out. You want to know who you're walking up to.",
       "Plate first, then the license. That's how you go home at the end of the day.",
       "That works. Next time run the plate and ask for the license, every time. One of those cars is stolen."},
      {"Time for a real one. Tell dispatch you're available, and take what they give you.",
       "Get there quick, but get there. Talk to people before you make up your mind.",
       "Nice work. You got there, you dealt with it, you closed it.",
       "It's closed, that's what counts. Get out and look at it yourself next time."},
      {"I dropped two shell casings around here before we came out. Go and find them. It's easier with your flashlight, or up close.",
       "Go slow, and look at the ground. Rain washes blood away, so don't leave it for later.",
       "Both of them. Those go to the lab, and the lab tells you who loaded the gun.", "That's them."},
      {"See the one on your map? I know that face. There's a warrant out. This one's yours.",
       "Cuffs first. Then their rights, then a search. In that order, or a judge throws it out.",
       "Rights, search, and a clean ride in. I couldn't have done it better.",
       "They're in. But read them their rights and search them, every time. You don't want to find the knife in your back seat."}};
  static_assert(sizeof(kList) / sizeof(kList[0]) == size_t(kLessons), "one row for each lesson");
  return kList[std::max(0, std::min(kLessons - 1, int(l)))];
}
inline const char* farewell(const Progress& p)
{
  const int n = wellDone(p);
  return n >= kLessons ? "That's all I have. I'm signing you off, with honors. I don't write that often."
         : n >= 3      ? "That's it, you're signed off. You'll do fine out here."
                       : "You're signed off. Slow down a little, and you'll do fine.";
}
} // namespace trainingrules
