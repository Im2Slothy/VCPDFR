#pragma once

// The drive test (Settings, "Drive test"): three of your department's cars of the same model are driven past you, one
// after the other, each dressed another way (as the game made it, with a ready-made look, part by part), and how often
// each loses all its speed in one frame is counted. The answer is on screen and in vcpdfr.log ("drive test: ...").
namespace drivetest
{
void toggle(); // starts it, or stops one that's running
bool on();
void tick(double now);
void clear(); // nothing in here waits (also run before a reload)
} // namespace drivetest
