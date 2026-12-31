#pragma once

// How the story behind a call is written down (stories.inc, stories_more.inc). No game calls: the tests read them all.

#include <vector>

enum class Fit
{
  None,  // nobody did wrong
  Cite,  // a ticket
  Arrest,
  Help   // they need help, not handcuffs
};
struct Said
{
  char who;
  const char* question;
  const char* answer;
  const char* note;
  char against;
};
struct Clue
{
  char where;
  const char* text;
  char against;
};
struct Press
{
  const char* say = nullptr;
  const char* admit = nullptr;
  const char* deny = nullptr;
};
struct Story
{
  const char* call;
  int guilt;
  Fit fit;
  const char* charge;
  float bac;
  const char* truth;
  const char* update;
  const char* shoutA;
  const char* shoutB;
  std::vector<Said> said;
  std::vector<Clue> clues;
  Press a, b;
};
