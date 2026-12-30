#pragma once

#include <string>

// VCPDFR's texts in other languages. A translation is a text file in mods\vcpdfr\lang\ that anyone can write: one line a
// text, English, a tab, the translation (docs/wiki/Translating.md). What the file doesn't have shows in English.
//
// Only what's drawn is translated, at the moment it's drawn: the log, vcpdfr.ini, what the code compares and what's said
// out loud stay English. So call tr() where a text is measured and drawn, never where it's made or kept.
namespace lang
{
// S as it's to be drawn. Give a finished text ("Booked Ana Ruiz at Hamlet."), before it's measured, cut or broken into
// lines. NOTE false: names and the like, which aren't missing from a file when they aren't in it.
std::string tr(const std::string& s, bool note = true);
// The same in capitals, whole alphabets of them (Cyrillic, accents).
std::string upper(const std::string& s);

void load();           // vcpdfr.ini's language= and its file
void tick(double now); // reads the file again when it's been saved
void openPage();       // Settings > Language
std::string current(); // what the language calls itself ("English")
}
