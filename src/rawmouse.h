#pragma once

// Holds the camera still while the mouse moves a pointer. Tequila reads the mouse's own moves (raw input) on a thread of
// its own and turns the camera with them, past ViceHook's blocks and the game's controls. For as long as hold() is
// called every frame, the moves it reads are nothing; the cursor on the screen still goes where the hand does.
namespace rawmouse
{
// FALSE: the program that hosts the game doesn't read the mouse this way (another launcher): nothing was done.
bool hold();
void release();       // at once; without it, a moment after the last hold()
void moved(int* dx, int* dy); // how far the hand went since the last call, while it's held
unsigned kept();      // moves kept from the camera since the start, for the log
void shutdown();      // before a reload: puts back what hold() changed
}
