#pragma once

// Made by tools/draw_head.py: the control head's pictures and where they go on it, in its pixels.

namespace head
{
constexpr float kW = 1060.f, kH = 564.f;
struct Picture
{
  const char* name;
  float x, y, w, h;
};
enum Id
{
  Day,
  Night,
  Logo,
  Standby,
  Rad,
  Hf,
  Wail,
  Yelp,
  T3,
  Man,
  Horn,
  Takedown,
  Alley1,
  Alley2,
  Tdflash,
  Scene,
  Tracer1,
  Tracer2,
  Inner,
  Tail,
  Override,
  Left,
  Right,
  Flash,
  Lamp,
  Dot,
  End1,
  End2,
  Lever,
  kPictures
};
constexpr Picture kPicture[kPictures] = {
    {"day", 0.f, 0.f, 1060.f, 564.f},
    {"night", 0.f, 0.f, 1060.f, 564.f},
    {"logo", 66.f, 182.f, 302.f, 66.f},
    {"standby", 38.f, 48.f, 142.f, 126.f},
    {"rad", 160.f, 48.f, 140.f, 126.f},
    {"hf", 280.f, 48.f, 142.f, 126.f},
    {"wail", 402.f, 48.f, 142.f, 126.f},
    {"yelp", 522.f, 48.f, 142.f, 126.f},
    {"t3", 644.f, 48.f, 140.f, 126.f},
    {"man", 764.f, 48.f, 142.f, 126.f},
    {"horn", 884.f, 48.f, 142.f, 126.f},
    {"takedown", 402.f, 174.f, 142.f, 128.f},
    {"alley1", 522.f, 174.f, 142.f, 128.f},
    {"alley2", 642.f, 174.f, 140.f, 128.f},
    {"tdflash", 762.f, 174.f, 140.f, 128.f},
    {"scene", 882.f, 174.f, 140.f, 128.f},
    {"tracer1", 402.f, 284.f, 142.f, 128.f},
    {"tracer2", 522.f, 284.f, 140.f, 128.f},
    {"inner", 642.f, 284.f, 140.f, 128.f},
    {"tail", 762.f, 284.f, 140.f, 128.f},
    {"override", 882.f, 284.f, 140.f, 128.f},
    {"left", 420.f, 412.f, 196.f, 126.f},
    {"right", 616.f, 412.f, 198.f, 126.f},
    {"flash", 812.f, 412.f, 198.f, 126.f},
    {"lamp", 82.f, 260.f, 66.f, 68.f},
    {"dot", 92.f, 444.f, 66.f, 68.f},
    {"end1", 44.f, 446.f, 70.f, 62.f},
    {"end2", 354.f, 446.f, 70.f, 62.f},
    {"lever", 38.f, 330.f, 104.f, 78.f},
};
// Lamp and Dot stand for the first of theirs; the lever's way is from off to all the way right.
constexpr float kLampStep = 59.00f, kDotStep = 43.5f, kLeverWay = 174.f;
}
