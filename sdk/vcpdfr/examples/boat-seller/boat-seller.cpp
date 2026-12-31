// Boat for sale. A call of your own for VCPDFR, start to finish.
//
// Dale has a boat on offer, cheap, today only. The caller knows the boat: it's theirs. Dale has a story, a bill of sale he
// printed himself, and now and then he'd rather run than show it to you.
//
// Build it with sdk\vcpdfr\build.bat boat-seller, and put BoatSeller.dll in mods\vcpdfr\plugins.
#include "natives.h" // ViceHook's: the game's own functions

#include "../../vcpdfr.hpp"

using namespace vcpdfr;

class BoatForSale : public Call
{
  Person dale, buyer;
  bool ran = false;

  // You're 170 m away and the street is there: make the scene.
  bool setup() override
  {
    dale = suspect(2.f, 0.f); // somebody who looks like they're from around here
    if (!dale)
      return false; // nobody could be made: the call ends as "Nothing found"
    dale.papers().name("Dale", "Pruitt").warrant("Theft of a vessel").nervous().file();
    buyer = person(3.2f, 1.f); // no suspect: goes back to the city when the call is over
    if (buyer)
      buyer.papers().name("Noreen", "Castell").calm().noWarrant().file();
    return true;
  }

  void arrived() override
  {
    radio::say("The caller says it's their boat in the pictures he's showing. It still has their name on it.");
    after(12.0, [this] {
      if (dale.stopped() || dale.inCuffs())
        return;
      if (chance(45))
        ran = true, dale.chase("Ran from a boat sale");
      else
        radio::notice("Dale waves at you. He seems to think you want a boat.");
    });
  }

  void frame() override
  {
    // In cuffs: what he had on him goes in a bag, once.
    if (dale && dale.inCuffs())
    {
      dale.bag("a bill of sale he printed himself", "folded in his shirt pocket");
      dale.charge(ran ? "Selling a stolen boat, and running from it" : "Selling a stolen boat");
      dale = Person();
    }
  }

  void over(const std::string& how) override { log("boat for sale: " + how); }
};

VCPDFR_PLUGIN("Boat for sale", "1.0", "VCPDFR", "Somebody is selling a boat that isn't theirs.")
{
  add<BoatForSale>(CallCard("boats_seller", "Boat for sale|Suspicious sale", "The caller found their own boat for sale in {district}. The seller is still there.")
                       .arrival("Talk to the man with the pictures. Ask who the boat belongs to.")
                       .often(5)
                       .when([] { return city::storm() != VC_STORM_OVERHEAD; })); // nobody buys a boat in a hurricane

  Row("Boat for sale", "Dispatch sends you the call now.").shown([] { return shift::on(); }).press([] {
    const std::string whyNot = offer("boats_seller");
    if (!whyNot.empty())
      radio::notice("No boats today: " + whyNot + ".");
  });
  return true;
}
