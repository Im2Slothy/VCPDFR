#pragma once

// Evidence at a scene, the lab, the fingerprint scanner and impounded cars (evidence.cpp).
#include "police.h"

namespace evidence
{
void tick(double now);
void draw(double now); // the numbered markers, and the scanner in your hand
void clear();          // off duty: markers and bags go

// What leaves something behind.
void shot(const Ped& by);                                                                 // each frame somebody fires
void dropped(const Ped& by);                                                              // their gun, giving up
void seized(const Ped& from, const std::vector<std::string>& things, const char* where); // found in a search

// The markers, for the third eye. 0: none there.
int at(float x, float y, float reach);
bool where(int id, Vector3* pos);
std::string name(int id);
void collect(int id);

// The fingerprint scanner: who they are, if the state has their prints.
void scan(const Ped& p);
bool scanning();

// A tow truck takes it to the impound lot, with what's in it listed.
bool impoundable(const Vehicle& v);
void impound(const Vehicle& v);

int backing(const std::string& name); // bags that stand behind a case against them
int news();                           // lab results you haven't looked at
void open();                          // the page: bags, the lab, impounded cars
} // namespace evidence
