#pragma once

// Evidence at a scene and its analysis, the fingerprint scanner and impounded cars (evidence.cpp).
#include "police.h"

namespace evidence
{
extern bool search; // it's hidden until you find it (vcpdfr.ini evidence_search)
void saveSettings();
void tick(double now);
void draw(double now); // the numbered markers, and the scanner in your hand
void clear();          // off duty: markers and bags go

// What leaves something behind.
void shot(const Ped& by);                                                                 // each frame somebody fires
void dropped(const Ped& by);                                                              // their gun, giving up
int practice(Vector3 at); // a shell casing for a lesson (training.cpp): its number
bool lies(int id);        // it hasn't been picked up
void seized(const Ped& from, const std::vector<std::string>& things, const char* where); // found in a search
void seized(const std::string& owner, const std::vector<std::string>& things, const char* where); // ... of somebody taken away already

void handedIn(const Ped& from, const std::string& what, const std::string& where); // by a plugin (api.cpp), on duty

// The markers, for the third eye. 0: none there.
int at(float x, float y, float reach);
bool where(int id, Vector3* pos);
std::string name(int id);
void collect(int id);

// Off an empty car's door, and off somebody's hands.
bool dustable(const Vehicle& v);
void dust(const Vehicle& v);
void swab(const Ped& p);

void breathTest(const Ped& p, float bac); // over the limit, and they drove

// Booked: their prints are on file, which can match what the lab already had.
void booked(const std::string& name);

// The fingerprint scanner: who they are, if the state has their prints.
void scan(const Ped& p);
bool scanning();

// A tow truck takes it to the impound lot, with what's in it listed.
bool impoundable(const Vehicle& v);
void impound(const Vehicle& v);

int backing(const std::string& name); // bags that stand behind a case against them
void closed(const std::string& name);  // that case has been heard: those bags don't stand behind another
std::string linked(const std::string& name); // "Bags 1, 3" that lead to them, "" none
int news();                           // results you haven't looked at
void open();                          // the page: bags, their sheets, impounded cars
} // namespace evidence
