// The MDT's own pages: people and plates, both with a box to type in.
#include "mdt.h"
#include "carlook.h"
#include "evidence.h"
#include "lang.h"
#include "mdtcard.h"
#include "plates.h"
#include "police.h"
#include "radio.h"

namespace mdt
{
namespace
{
std::string g_name, g_plate;

std::string nothing()
{
  return std::string();
}

constexpr uint32_t kGood = 0x2E9D62FF, kWarn = 0xF0A93BFF, kBad = 0xD8413AFF;

std::string capital(std::string s)
{
  if (!s.empty())
    s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
  return s;
}

std::string small(std::string s)
{
  for (char& c : s)
    c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// "4471 COCONUT GROVE AVE" as you'd write it.
std::string spelled(std::string s)
{
  bool start = true;
  for (char& c : s)
  {
    c = char(start ? std::toupper(static_cast<unsigned char>(c)) : std::tolower(static_cast<unsigned char>(c)));
    start = c == ' ' || c == '-';
  }
  return s;
}

using CardRef = std::shared_ptr<const Card>;

// Somebody with you. What's on file only shows once they've been run.
CardRef personCard(const Ped& p, const std::string& next)
{
  auto c = std::make_shared<Card>();
  c->kind = Card::Kind::Person, c->title = persona::name(p), c->woman = !persona::male(p), c->next = next;
  std::string value, about;
  bool flagged = false;
  const bool run = records::person(p, &value, &about, &flagged);
  if (!persona::identified(p))
    c->lines = {"You don't know who this is yet: ask for their ID."};
  else
  {
    const persona::Record r = persona::of(p);
    const hud::IdCard id = contacts::cardOf(p);
    c->lines = {core::fmt("%s, %d, %s %02d/%02d/%d", lang::tr(c->woman ? "Female" : "Male").c_str(), r.age, lang::tr("born").c_str(), r.month, r.day, r.year),
                spelled(id.street) + ", " + spelled(id.city.substr(0, id.city.find(',')))};
    if (run)
    {
      const bool valid = r.license == "Valid";
      if (!r.warrant.empty())
        c->verdict = Card::Verdict::Stop, c->word = "WARRANT", c->why = capital(lang::tr(r.warrant));
      else if (!valid)
        c->verdict = Card::Verdict::Caution, c->word = "CAUTION", c->why = r.license == "None" ? "No driver license" : "License " + small(r.license);
      else
        c->verdict = Card::Verdict::Clear, c->word = "NO WANTS";
      c->facts.push_back({"License", r.license, id.number, valid ? kGood : kWarn});
      c->facts.push_back({"History", r.priorArrests == 0 ? std::string("No arrests") : r.priorArrests == 1 ? std::string("1 arrest") : core::fmt(lang::tr("%d arrests").c_str(), r.priorArrests), ""});
    }
    const std::string bags = evidence::linked(persona::realName(p));
    if (!bags.empty())
      c->facts.push_back({"Evidence", bags, ""});
  }
  const std::string now = contacts::status(p);
  if (!now.empty())
    c->facts.push_back({"Right now", now, ""});
  return c;
}

// A car, with what came back for its plate once it was run.
CardRef makeCarCard(const Vehicle& v, const std::string& next)
{
  auto c = std::make_shared<Card>();
  c->kind = Card::Kind::Car, c->next = next;
  const std::string look = carlook::describe(v);
  c->title = look.empty() ? std::string("Vehicle") : look;
  std::string value, about;
  bool flagged = false;
  if (!records::car(v, &value, &about, &flagged))
  {
    c->plate = plates::card(v, true);
    c->plate.text = contacts::plateOf(v);
    c->lines = {"Not run yet"};
    return c;
  }
  const Ped with = contacts::ownerOf(v), p = with.valid() ? with : game::driverOf(v);
  const persona::VehicleRecord r = persona::vehicle(v, p);
  c->plate = plates::card(v, r.registration == "Valid");
  c->plate.text = contacts::plateOf(v);
  if (r.stolen)
    c->verdict = Card::Verdict::Stop, c->word = "STOLEN", c->why = "Reported stolen";
  else if (!r.ownerWanted.empty())
    c->verdict = Card::Verdict::Stop, c->word = "WANTED OWNER", c->why = capital(lang::tr(r.ownerWanted));
  else if (r.registration != "Valid")
    c->verdict = Card::Verdict::Caution, c->word = "CAUTION", c->why = "Registration " + small(r.registration);
  else if (r.insurance != "Insured")
    c->verdict = Card::Verdict::Caution, c->word = "CAUTION", c->why = "Not insured";
  else
    c->verdict = Card::Verdict::Clear, c->word = "NOTHING ON FILE";
  c->facts.push_back({"Owner", r.owner, r.ownerIsDriver ? "At the wheel" : "", 0, "Owner"});
  c->facts.push_back({"Registration", r.registration, "", r.registration == "Valid" ? kGood : kWarn});
  c->facts.push_back({"Insurance", r.insurance, "", r.insurance == "Insured" ? kGood : kWarn});
  return c;
}

// Looked up a few times a second, not every frame: a list has many cars.
CardRef carCard(const Vehicle& v, const std::string& next)
{
  struct Kept
  {
    Vehicle v;
    std::string next;
    CardRef card;
    double until;
  };
  static std::vector<Kept> s_kept;
  const double now = core::now();
  s_kept.erase(std::remove_if(s_kept.begin(), s_kept.end(), [now](const Kept& k) { return now >= k.until; }), s_kept.end());
  for (const Kept& k : s_kept)
    if (k.v == v && k.next == next)
      return k.card;
  s_kept.push_back({v, next, makeCarCard(v, next), now + 0.3});
  return s_kept.back().card;
}

ui::Item titled(const std::string& name, CardRef card)
{
  ui::Item it = ui::section(name);
  it.card = std::move(card);
  return it;
}

void personPage(const Ped& p);

// The police menu has no room for a card: the same in rows.
void inRows(ui::Items& rows, const Card& c)
{
  auto line = [&](const std::string& label, const std::string& value) { rows.push_back(ui::info(label, [value] { return value; })); };
  if (!c.word.empty())
    line(c.word, c.why);
  for (const std::string& l : c.lines)
    line(l, "");
  for (const Card::Fact& f : c.facts)
    line(f.label, f.value);
  for (const std::string& l : c.log)
    line(l, "");
}

// The registered owner, as the state has them. The same for the same name every time.
CardRef ownerCard(const persona::VehicleRecord& r, const Ped& driver, const std::string& car, const std::string& next)
{
  auto c = std::make_shared<Card>();
  c->kind = Card::Kind::Person, c->title = r.owner, c->next = next;
  persona::Record who;
  hud::IdCard id;
  if (r.ownerIsDriver && driver.valid() && game::exists(driver))
    who = persona::of(driver), id = contacts::cardOf(driver), c->woman = !persona::male(driver);
  else
  {
    uint64_t s = 0x0DDBA11ull;
    for (char ch : r.owner)
      s = core::mix64(s ^ uint8_t(ch));
    const uint64_t seed = s;
    auto roll = [&s](int n) { return s = core::mix64(s + 0x9E3779B97F4A7C15ull), int(s % uint64_t(n)); };
    const size_t space = r.owner.find(' ');
    who.first = r.owner.substr(0, space), who.last = space == std::string::npos ? std::string() : r.owner.substr(space + 1);
    c->woman = persona::womansName(who.first);
    SYSTEMTIME today{};
    GetLocalTime(&today);
    who.month = 1 + roll(12), who.day = 1 + roll(28), who.age = 21 + roll(48);
    who.year = today.wYear - who.age - (who.month * 100 + who.day > today.wMonth * 100 + today.wDay ? 1 : 0);
    who.license = roll(100) < 90 ? "Valid" : "Expired";
    who.warrant = r.ownerWanted, who.priorArrests = roll(100) < 85 ? 0 : 1 + roll(2);
    id = contacts::cardFor(seed, !c->woman, who);
  }
  const bool valid = who.license == "Valid";
  c->lines = {core::fmt("%s, %d, %s %02d/%02d/%d", lang::tr(c->woman ? "Female" : "Male").c_str(), who.age, lang::tr("born").c_str(), who.month, who.day, who.year),
              spelled(id.street) + ", " + spelled(id.city.substr(0, id.city.find(',')))};
  if (!who.warrant.empty())
    c->verdict = Card::Verdict::Stop, c->word = "WARRANT", c->why = capital(lang::tr(who.warrant));
  else if (!valid)
    c->verdict = Card::Verdict::Caution, c->word = "CAUTION", c->why = who.license == "None" ? "No driver license" : "License " + small(who.license);
  else
    c->verdict = Card::Verdict::Clear, c->word = "NO WANTS";
  c->facts.push_back({"License", who.license, id.number, valid ? kGood : kWarn});
  c->facts.push_back({"History", who.priorArrests == 0 ? std::string("No arrests") : who.priorArrests == 1 ? std::string("1 arrest") : core::fmt(lang::tr("%d arrests").c_str(), who.priorArrests), ""});
  c->facts.push_back({"Registered car", car, ""});
  return c;
}

// Pressed: the fullest page there is of them.
void openOwner(const Vehicle& v)
{
  if (!game::exists(v))
    return;
  const Ped with = contacts::ownerOf(v), p = with.valid() ? with : game::driverOf(v);
  const persona::VehicleRecord r = persona::vehicle(v, p);
  if (r.ownerIsDriver && with.valid() && persona::identified(with))
    return personPage(with);
  if (!criminals::openFile(r.owner) && !records::openPerson(r.owner))
    openKept(r.owner, ownerCard(r, p, carlook::describe(v), ""));
}

void carPage(const Vehicle& v)
{
  ui::push({contacts::plateOf(v).empty() ? std::string("No plate") : contacts::plateOf(v), [v](ui::Items& rows) {
              if (!game::exists(v))
                return rows.push_back(ui::info("That car is gone", nothing));
              rows.push_back(titled("Vehicle", carCard(v, "")));
              const Ped p = contacts::ownerOf(v);
              std::string value, about;
              bool flagged = false;
              if (records::car(v, &value, &about, &flagged))
              {
                const Ped at = p.valid() ? p : game::driverOf(v);
                ui::Item owner = ui::action("Owner", "Who it's registered to.", [v] { openOwner(v); });
                owner.card = ownerCard(persona::vehicle(v, at), at, carlook::describe(v), "Open");
                rows.push_back(owner);
              }
              if (p.valid())
              {
                ui::Item with = ui::action("Stopped in it", "", [p] { personPage(p); });
                with.card = personCard(p, "Open");
                rows.push_back(with);
              }
              rows.push_back(ui::action("Run it again", "", [v] { contacts::runPlateOnScreen(v); }));
            }});
}

// Their page. Somebody whose name you know is run by opening it.
void personPage(const Ped& p)
{
  std::string value, about;
  bool flagged = false;
  if (persona::identified(p) && !records::person(p, &value, &about, &flagged))
    contacts::runOnScreen(p);
  // Taken to jail, or gone from the street: what's on file stays on the screen.
  const std::string name = persona::name(p);
  const CardRef kept = cardNow(p);
  ui::push({name, [p, name, kept](ui::Items& rows) {
              if (!game::exists(p))
              {
                rows.push_back(titled("Person", kept));
                if (!up())
                  inRows(rows, *kept);
                if (criminals::onFile(name))
                  rows.push_back(ui::action("Their criminal file", "", [name] { criminals::openFile(name); }));
                rows.push_back(ui::action("Back", "", [] { ui::pop(); }));
                return;
              }
              rows.push_back(titled("Person", personCard(p, "")));
              const Vehicle v = contacts::carOf(p);
              if (v.valid())
              {
                ui::Item car = ui::action("Their car", "", [v] {
                  std::string a, b;
                  bool f = false;
                  if (!records::car(v, &a, &b, &f))
                    contacts::runPlateOnScreen(v);
                  carPage(v);
                });
                car.card = carCard(v, "Open");
                rows.push_back(car);
              }
              rows.push_back(ui::link("Commands", "", [p] { contacts::openFor(p); }));
              if (persona::identified(p))
                rows.push_back(ui::action("Run their name again", "", [p] { contacts::runOnScreen(p); }));
            }});
}

// Where a car is from yours.
std::string whereIs(const Vehicle& v)
{
  const Vector3 me = game::pos(game::me()), at = game::pos(v);
  const float h = game::heading(game::me()) * 0.0174533f, fx = -std::sin(h), fy = std::cos(h);
  const float dx = at.x - me.x, dy = at.y - me.y, ahead = dx * fx + dy * fy, right = dx * fy - dy * fx;
  const char* const way = std::fabs(ahead) >= std::fabs(right) ? (ahead >= 0.f ? "ahead" : "behind") : right >= 0.f ? "right" : "left";
  return core::distance(game::distTo(v)) + " " + way;
}

// The cars around you, looked for again every second or so.
struct Seen
{
  Vehicle car;
  std::string plate, look;
  float distance = 0.f;
};
const std::vector<Seen>& carsAround()
{
  static std::vector<Seen> s_cars;
  static double s_next = 0;
  const double now = core::now();
  if (now < s_next)
    return s_cars;
  s_next = now + 1.0;
  s_cars.clear();
  const Vehicle mine = game::vehicleOf(game::me());
  for (const Vehicle& v : game::nearbyVehicles(60.f, 40))
    if (game::exists(v) && v != mine && !lightbar::policeCar(v))
      s_cars.push_back({v, contacts::plateOf(v), "", game::distTo(v)});
  std::sort(s_cars.begin(), s_cars.end(), [](const Seen& a, const Seen& b) { return a.distance < b.distance; });
  if (s_cars.size() > 14)
    s_cars.resize(14);
  for (Seen& s : s_cars)
    s.look = carlook::describe(s.car);
  return s_cars;
}

// Letters and digits only: "abc1de" finds ABC 1DE.
std::string squeezed(const std::string& s)
{
  std::string out;
  for (char c : s)
    if (std::isalnum(static_cast<unsigned char>(c)))
      out += char(std::toupper(static_cast<unsigned char>(c)));
  return out;
}

void people(ui::Items& items)
{
  items.push_back(ui::field("Name", &g_name, "Type a first or last name",
                            "Everyone you've run, stopped or arrested, the BOLOs and the criminal files. The list follows as "
                            "you type; Backspace takes a letter off.",
                            [] { radio::sfx(radio::Sfx::Select); }));
  int found = 0;
  bool heading = false, flagged = false;
  std::string onFile, about;
  for (const Ped& p : contacts::withYou())
  {
    const std::string name = persona::name(p);
    if (!records::matches(name, g_name))
      continue;
    if (!heading)
      items.push_back(ui::section("With you now")), heading = true;
    ++found;
    ui::Item it = ui::action(name, "Their license, warrants and arrests, and everything you can do with them.", [p] { personPage(p); });
    it.card = personCard(p, persona::identified(p) && !records::person(p, &onFile, &about, &flagged) ? "Run their name" : "Open");
    const std::string status = contacts::status(p);
    it.value = [status] { return status; };
    items.push_back(it);
  }
  found += records::rows(items, "Checked this shift", g_name, true);
  found += criminals::rows(items, "Criminal files", g_name);
  if (!found)
    items.push_back(ui::info(g_name.empty() ? "No one yet" : "No record of " + g_name, nothing,
                             g_name.empty() ? "People you run or arrest are listed here." : "Nobody by that name on file."));
}

void plates(ui::Items& items)
{
  items.push_back(ui::field("Plate", &g_plate, "Type a plate, or part of one",
                            "The cars around you and the ones you've run. The list follows as you type; Backspace takes a "
                            "letter off.",
                            [] { radio::sfx(radio::Sfx::Select); }));
  const std::string want = squeezed(g_plate);
  bool heading = false;
  int found = 0;
  for (const Seen& s : carsAround())
  {
    if (!game::exists(s.car) || squeezed(s.plate).find(want) == std::string::npos)
      continue;
    if (!heading)
      items.push_back(ui::section("Around you")), heading = true;
    ++found;
    const Vehicle v = s.car;
    std::string value, about;
    bool flagged = false;
    const bool run = records::car(v, &value, &about, &flagged) || platereader::known(v, &value, &about, &flagged);
    // (What it is beside its plate: that's what you look for on the street.)
    const std::string &look = s.look, plate = s.plate.empty() ? std::string("No plate") : s.plate;
    ui::Item it = ui::action(look.empty() ? plate : plate + "  \xC2\xB7  " + look, run ? about : "Select it to run the plate: its owner, registration, insurance, and whether it's stolen.",
                             [v, run] {
                               if (!run)
                                 contacts::runPlateOnScreen(v);
                               carPage(v);
                             });
    it.card = carCard(v, run ? "Open" : "Run the plate");
    const Ped owner = contacts::ownerOf(v);
    const std::string stopped = owner.valid() ? "stopped, " : "";
    it.value = [run, value, stopped, v] { return (run ? value + "  " : std::string()) + stopped + whereIs(v); };
    if (run)
      it.color = flagged ? (value == "STOLEN" || value == "WANTED OWNER" ? ui::kRed : ui::kAmber) : ui::kGreen;
    items.push_back(it);
  }
  found += platereader::rows(items, [&want](const std::string& plate) { return squeezed(plate).find(want) != std::string::npos; });
  found += records::rows(items, "Run this shift", g_plate, false);
  if (!found)
    items.push_back(ui::info(g_plate.empty() ? "No cars around" : "No match for " + g_plate, nothing,
                             g_plate.empty() ? "Cars within 200 feet or so are listed here." : "None of the cars around you, and none you've run."));
}
} // namespace

void openPeople()
{
  g_name.clear();
  ui::push({"People", people});
}

void openCar(const Vehicle& v)
{
  if (!game::exists(v))
    return core::notify("That car is gone.");
  carPage(v);
}

void openKept(const std::string& name, std::shared_ptr<const Card> card)
{
  for (const Ped& p : contacts::withYou())
    if (persona::identified(p) && persona::realName(p) == name)
      return personPage(p);
  if (!card)
    return;
  ui::push({name, [name, card](ui::Items& rows) {
              rows.push_back(titled("Person", card));
              if (!up())
                inRows(rows, *card);
              if (card->log.empty() && criminals::onFile(name))
                rows.push_back(ui::action("Their criminal file", "", [name] { criminals::openFile(name); }));
              rows.push_back(ui::action("Back", "", [] { ui::pop(); }));
            }});
}

std::shared_ptr<const Card> cardNow(const Ped& p)
{
  auto c = std::make_shared<Card>(*personCard(p, ""));
  c->facts.erase(std::remove_if(c->facts.begin(), c->facts.end(), [](const Card::Fact& f) { return f.label == "Right now"; }), c->facts.end());
  return c;
}

void openPerson(const std::string& name)
{
  for (const Ped& p : contacts::withYou())
    if (persona::identified(p) && persona::realName(p) == name)
      return personPage(p);
  if (criminals::openFile(name) || records::openPerson(name))
    return;
  openPeople();
  g_name = name;
}

void openPlates()
{
  g_plate.clear();
  ui::push({"Plates", plates});
}
} // namespace mdt
