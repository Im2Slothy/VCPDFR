#pragma once

// The third eye itself: it is the pointer, no arrow with it. The overlay is drawn once a game frame, so a pointer on it trails
// behind the hand at 20 frames a second. This one is a small window of its own that follows the cursor at full speed.
namespace pointer
{
// Call every frame it should show; it goes by itself a moment after the last call. FALSE: there's no such window (or not
// yet), draw one on the overlay. lit: it's over something.
bool show(bool lit = false);
void hide();
void shutdown(); // before a reload: tells its thread to stop, doesn't wait
}
