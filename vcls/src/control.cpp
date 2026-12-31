#include "control.h"

#include <algorithm>

namespace control
{
using synth::Click;

bool Loadout::cycles(int tone) const
{
  for (size_t i = 0; i < tones.size() && i < use.size(); ++i)
    if (tones[i] == tone)
      return use[i] == Use::CycleAndKey || use[i] == Use::CycleOnly;
  return false;
}

int Loadout::next(int tone) const
{
  if (tones.empty())
    return -1;
  const auto it = std::find(tones.begin(), tones.end(), tone);
  const size_t from = it == tones.end() ? 0 : size_t(it - tones.begin()) + 1;
  for (size_t i = 0; i < tones.size(); ++i)
  {
    const int t = tones[(from + i) % tones.size()];
    if (cycles(t))
      return t;
  }
  return -1;
}

bool Loadout::setUse(size_t i, Use u)
{
  if (i >= use.size())
    return false;
  const Use before = use[i];
  use[i] = u;
  if (next(-1) >= 0)
    return true;
  use[i] = before;
  return false;
}

void Panel::silence(Box& b)
{
  if (b.main >= 0)
    b.last = b.main;
  b.main = b.aux = -1;
  b.mainPaused = false;
  b.tryAt = -1;
}

void Panel::leave(Box& b, const Rules& r)
{
  if (r.parkKill)
    silence(b);
  // Nobody holds the horn or the manual button any more.
  b.air = -1;
  b.tryAt = -1;
  b.mainPaused = b.cycleHeld = b.hornHeld = b.manual = b.man = false;
}

Outcome Panel::step(Box& b, const Loadout& l, const Rules& r, const Buttons& now, bool lightsOn, double time)
{
  Outcome out;
  auto click = [&](Click c) { out.clicks.push_back(c); };
  b.lights = lightsOn;
  if (!b.lights)
    silence(b);

  if (now.lock)
  {
    locked = !locked;
    m_lockedPresses = 0;
    out.lockToggled = true;
    click(Click::Lock);
  }

  const bool cyclePressed = now.cycle && !b.cycleHeld, hornPressed = now.horn && !b.hornHeld;
  const bool cycleReleased = !now.cycle && b.cycleHeld, hornReleased = !now.horn && b.hornHeld;
  b.cycleHeld = now.cycle;
  b.hornHeld = now.horn;

  if (locked)
  {
    if (now.lights || now.siren || now.aux || now.tone >= 0 || cyclePressed || hornPressed || now.next || now.nextOff || now.pick >= 0 ||
        now.stage >= 0 || now.other)
    {
      ++m_lockedPresses;
      if (m_lockedPresses >= r.lockFirst && (m_lockedPresses - r.lockFirst) % std::max(1, r.lockEvery) == 0)
      {
        out.lockedReminder = true;
        click(Click::LockedPress);
      }
    }
    b.manual = b.man = false;
    b.air = -1;
    b.mainPaused = false;
    return out;
  }

  // After the last tone, the next one is none, or all is off.
  const int after = l.next(b.main);
  auto place = [&](int t) { return std::find(l.tones.begin(), l.tones.end(), t) - l.tones.begin(); };
  const bool last = after < 0 || place(after) <= place(b.main);
  const bool allOff = now.nextOff && b.main >= 0 && last, next = (now.next || now.nextOff) && !allOff;

  bool touched = now.horn || now.cycle || now.manual || now.next || now.nextOff || now.stage >= 0 || now.other;
  const bool lightsTo = allOff ? false : now.lights ? !b.lights : now.stage >= 0 ? now.stage > 0 : now.pick >= 0 || b.lights;
  if (lightsTo != b.lights)
  {
    touched = true;
    b.lights = lightsTo;
    out.lights = b.lights ? 1 : 0;
    click(b.lights ? Click::LightsOn : Click::LightsOff);
    if (!b.lights)
      silence(b);
  }

  if (next && b.main >= 0 && !last)
  {
    b.main = after;
    click(Click::Up);
  }
  else if (now.siren || next || (now.stage == 1 && b.main >= 0) || (now.stage == 2 && b.main < 0))
  {
    touched = true;
    if (b.main >= 0)
    {
      b.last = b.main;
      b.main = -1;
      click(Click::Down);
    }
    else if (b.lights)
    {
      b.main = !r.standby && l.cycles(b.last) ? b.last : l.next(-1);
      if (b.main >= 0)
        click(Click::Up);
    }
  }

  if (now.aux || (now.stage == 1 && b.aux >= 0))
  {
    touched = true;
    if (b.aux >= 0)
    {
      b.aux = -1;
      click(Click::Down);
    }
    else if (b.lights && l.aux >= 0)
    {
      b.aux = l.aux;
      click(Click::Up);
    }
  }

  int chosen = b.lights ? now.pick : -1;
  if (now.tone >= 0 && b.lights && size_t(now.tone) < l.tones.size())
  {
    const Use u = l.use[size_t(now.tone)];
    if (u == Use::CycleAndKey || u == Use::KeyOnly)
      chosen = l.tones[size_t(now.tone)];
  }
  if (chosen >= 0)
  {
    touched = true;
    if (b.main == chosen)
    {
      b.last = b.main;
      b.main = -1;
      click(Click::Down);
    }
    else
    {
      b.main = chosen;
      click(Click::Up);
    }
  }

  // The cycle button: with a siren on, the next tone when it's let go; with none, a manual siren for as long as it's
  // held. What it is gets settled when it goes down, so a siren started meanwhile doesn't also change its tone.
  if (cyclePressed && r.tapStarts && b.lights && b.main < 0)
  {
    // It sounds at once. Letting go soon leaves it on, later ends it: a siren that is only tapped doesn't die again.
    b.main = !r.standby && l.cycles(b.last) ? b.last : l.next(-1);
    if (b.main >= 0)
    {
      b.tryAt = time;
      click(Click::Up);
    }
  }
  else if (cyclePressed)
  {
    b.manual = b.main < 0;
    if (b.manual && r.clickManual)
      click(Click::Press);
  }
  if (cycleReleased)
  {
    if (b.tryAt >= 0)
    {
      if (time - b.tryAt > r.tapFor && b.main >= 0)
      {
        b.last = b.main;
        b.main = -1;
        click(Click::Down);
      }
    }
    else if (b.manual)
    {
      if (r.clickManual)
        click(Click::Release);
    }
    else if (b.main >= 0)
    {
      const int t = l.next(b.main);
      if (t >= 0)
        b.main = t;
      click(Click::Up);
    }
    b.manual = false;
    b.tryAt = -1;
  }
  if (r.clickHorn && hornPressed)
    click(Click::Press);
  if (r.clickHorn && hornReleased)
    click(Click::Release);

  b.man = now.manual && l.manual >= 0;
  const bool manual = b.man || (b.manual && now.cycle && b.main < 0);
  b.air = manual ? (now.horn ? l.manualHorn : l.manual) : now.horn ? l.horn : -1;
  b.mainPaused = manual ? b.main >= 0 : r.hornCutsSiren && now.horn && l.horn >= 0;

  if (touched || !b.lights || b.main >= 0 || b.aux >= 0 || r.remindEvery <= 0)
    b.quietSince = time;
  else if (time - b.quietSince >= r.remindEvery)
  {
    b.quietSince = time;
    click(Click::Reminder);
  }
  return out;
}

TapOrHold::What TapOrHold::step(bool down, double time)
{
  if (!down)
  {
    const bool tapped = m_since >= 0 && !m_long;
    m_since = -1, m_long = false;
    return tapped ? Tapped : Nothing;
  }
  if (m_since < 0)
    m_since = time;
  if (m_long || time - m_since < m_most)
    return Nothing;
  m_long = true;
  return Held;
}

void Signals::hazard(std::vector<Click>* clicks)
{
  state = state == Hazard ? None : Hazard;
  clicks->push_back(state == Hazard ? Click::HazardOn : Click::HazardOff);
}

bool Signals::step(bool left, bool right, bool hazardHeld, float speed, double time, std::vector<Click>* clicks)
{
  const State before = state;
  if (left)
    state = state == Left ? None : Left;
  else if (right)
    state = state == Right ? None : Right;

  if (!hazardHeld)
    m_heldSince = -1, m_answered = false;
  else if (m_heldSince < 0)
    m_heldSince = time;
  else if (!m_answered && time - m_heldSince >= hazardHold)
  {
    m_answered = true; // once each time it's held
    state = state == Hazard ? None : Hazard;
    if (clicks)
      clicks->push_back(state == Hazard ? Click::HazardOn : Click::HazardOff);
  }

  // A turn signal goes off by itself once you've driven on from the turn.
  if ((state != Left && state != Right) || speed < cancelSpeed || state != before)
    m_fastSince = -1;
  else if (m_fastSince < 0)
    m_fastSince = time;
  else if (time - m_fastSince >= cancelAfter)
  {
    state = None;
    m_fastSince = -1;
  }
  return state != before;
}
}
