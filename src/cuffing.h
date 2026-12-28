// The arrest: where the officer is, seen from the one they cuff, through the game's own arrest clips. Plain numbers and
// geometry, no game calls.
//
// They were read off the clips themselves (gameplay@grapple@unarmed@arrest@... and @arrest_pt2@...): the game made them
// in pairs, one for each of the two, and they only fit together from these places. Three ways into it:
//   standing: the officer takes hold of them from behind, in front or a side, then cuffs them on their feet;
//   lying: they're rolled onto their front, the officer kneels on their back and cuffs them there;
//   running: the officer tackles them from any of eight directions, and it goes on as above.
// The cuffs come off with the clip that lets go of someone. The game has no pat down: that's put together from its clips
// of taking a thing at different heights, the officer standing behind them.
#pragma once

#include <algorithm>
#include <cmath>

namespace cuffing
{
// To the suspect's right and ahead of them in metres; turned from the way they face in degrees (anticlockwise).
struct At
{
  float x = 0.f, y = 0.f, yaw = 0.f;
};

// Ten a second, the last one at the clip's end (or where it's cut).
constexpr At kBackPath[] = {
    {-0.17f, -1.55f, 0}, {-0.16f, -1.52f, 0}, {-0.14f, -1.40f, 0}, {-0.14f, -1.08f, 0}, {-0.14f, -0.68f, 0},
    {-0.21f, -0.37f, -37.f}, {-0.27f, -0.33f, -68.f}, {-0.24f, -0.30f, -63.f}, {-0.21f, -0.25f, -67.f},
    {-0.16f, -0.18f, -84.f}, {-0.16f, -0.16f, -90.f}};
constexpr At kFrontPath[] = {
    {0.17f, 1.60f, 173.f}, {0.15f, 1.47f, 173.f}, {0.08f, 1.23f, 173.f}, {-0.13f, 0.87f, 173.f},
    {-0.26f, 0.56f, 177.f}, {-0.31f, 0.36f, -160.f}, {-0.35f, 0.21f, -134.f}, {-0.38f, 0.11f, -116.f},
    {-0.40f, 0.05f, -108.f}, {-0.41f, 0.01f, -101.f}, {-0.40f, -0.02f, -88.f}, {-0.37f, -0.08f, -78.f},
    {-0.34f, -0.11f, -82.f}, {-0.29f, -0.15f, -88.f}, {-0.24f, -0.16f, -90.f}, {-0.20f, -0.16f, -90.f},
    {-0.16f, -0.16f, -90.f}};
constexpr At kLeftPath[] = {
    {-1.42f, 0.12f, -96.f}, {-1.34f, 0.10f, -97.f}, {-1.25f, 0.05f, -98.f}, {-1.04f, -0.02f, -100.f},
    {-0.75f, -0.10f, -101.f}, {-0.41f, -0.17f, -99.f}, {-0.31f, -0.04f, -99.f}, {-0.30f, 0.09f, -96.f},
    {-0.30f, 0.05f, -91.f}, {-0.28f, -0.05f, -83.f}, {-0.27f, -0.09f, -80.f}, {-0.26f, -0.12f, -82.f},
    {-0.22f, -0.16f, -87.f}, {-0.17f, -0.16f, -90.f}, {-0.16f, -0.16f, -90.f}, {-0.16f, -0.16f, -90.f},
    {-0.16f, -0.16f, -90.f}};
constexpr At kRightPath[] = {
    {1.70f, -0.20f, 90.f}, {1.61f, -0.20f, 90.f}, {1.44f, -0.23f, 90.f}, {1.13f, -0.25f, 89.f}, {0.78f, -0.43f, 78.f},
    {0.30f, -0.55f, 54.f}, {-0.07f, -0.43f, 25.f}, {-0.28f, -0.46f, -33.f}, {-0.44f, -0.11f, -108.f},
    {-0.39f, 0.13f, -147.f}, {-0.33f, 0.18f, -130.f}, {-0.35f, 0.04f, -99.f}, {-0.29f, -0.07f, -90.f},
    {-0.20f, -0.14f, -90.f}, {-0.16f, -0.16f, -90.f}};
constexpr At kCuffPath[] = {
    {-0.17f, -0.16f, -91.f}, {-0.15f, -0.20f, -74.f}, {-0.11f, -0.24f, -55.f}, {-0.10f, -0.25f, -37.f},
    {-0.09f, -0.30f, -22.f}, {-0.04f, -0.32f, -14.f}, {-0.04f, -0.29f, -15.f}, {-0.05f, -0.29f, -22.f},
    {-0.09f, -0.28f, -33.f}, {-0.07f, -0.28f, -32.f}, {-0.05f, -0.27f, -19.f}, {-0.06f, -0.32f, -13.f},
    {-0.12f, -0.35f, -10.f}, {-0.23f, -0.30f, -17.f}, {-0.27f, -0.28f, -23.f}, {-0.18f, -0.29f, -17.f},
    {-0.17f, -0.30f, -17.f}, {-0.22f, -0.32f, -24.f}, {-0.24f, -0.33f, -30.f}, {-0.29f, -0.33f, -31.f},
    {-0.32f, -0.32f, -31.f}, {-0.34f, -0.29f, -29.f}, {-0.30f, -0.28f, -21.f}, {-0.28f, -0.31f, -12.f},
    {-0.29f, -0.30f, -12.f}, {-0.33f, -0.27f, -19.f}, {-0.35f, -0.28f, -27.f}, {-0.37f, -0.30f, -33.f},
    {-0.37f, -0.36f, -33.f}, {-0.28f, -0.48f, -21.f}, {-0.13f, -0.55f, -3.f}, {-0.04f, -0.55f, 9.f},
    {-0.04f, -0.53f, 12.f}, {-0.09f, -0.48f, 6.f}, {-0.12f, -0.40f, -4.f}, {-0.13f, -0.34f, -20.f},
    {-0.20f, -0.27f, -44.f}, {-0.25f, -0.24f, -64.f}, {-0.23f, -0.28f, -68.f}, {-0.16f, -0.30f, -63.f},
    {-0.06f, -0.31f, -58.f}, {0.04f, -0.32f, -49.f}, {0.08f, -0.35f, -50.f}, {0.04f, -0.38f, -58.f},
    {-0.02f, -0.39f, -62.f}, {-0.03f, -0.38f, -57.f}, {-0.05f, -0.37f, -50.f}, {-0.04f, -0.37f, -35.f},
    {0.02f, -0.38f, -18.f}, {0.12f, -0.37f, 1.f}, {0.16f, -0.33f, 13.f}, {0.13f, -0.37f, 13.f}, {0.09f, -0.40f, 10.f},
    {0.07f, -0.40f, 7.f}, {0.05f, -0.39f, 4.f}, {0.03f, -0.37f, 2.f}, {0.05f, -0.36f, 0}, {0.09f, -0.35f, 0},
    {0.15f, -0.35f, 0}, {0.17f, -0.34f, 0}, {0.17f, -0.33f, 0}, {0.17f, -0.34f, 0}};
constexpr At kLetGoPath[] = {
    {-0.16f, -0.16f, -90.f}, {-0.17f, -0.16f, -90.f}, {-0.24f, -0.19f, -98.f}, {-0.45f, -0.15f, -110.f},
    {-0.65f, 0.12f, -124.f}, {-0.63f, 0.47f, -126.f}, {-0.65f, 0.57f, -123.f}, {-0.71f, 0.67f, -119.f},
    {-0.74f, 0.78f, -119.f}, {-0.76f, 0.86f, -120.f}, {-0.76f, 0.91f, -121.f}, {-0.76f, 0.91f, -121.f},
    {-0.76f, 0.91f, -121.f}, {-0.76f, 0.91f, -121.f}, {-0.76f, 0.91f, -121.f}, {-0.76f, 0.91f, -121.f}};
constexpr At kKneelPath[] = {
    {0.16f, -1.48f, 0}, {0.17f, -1.46f, 0}, {0.21f, -1.44f, 0}, {0.25f, -1.32f, 0}, {0.33f, -1.07f, 0},
    {0.40f, -0.80f, 0}, {0.41f, -0.53f, 0}, {0.39f, -0.30f, 2.f}, {0.40f, -0.13f, 9.f}, {0.43f, -0.06f, 19.f},
    {0.46f, -0.04f, 30.f}, {0.49f, -0.06f, 39.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}};
constexpr At kGroundPath1[] = {
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f},
    {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f},
    {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f},
    {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f},
    {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f},
    {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f},
    {0.49f, -0.06f, 42.f}, {0.49f, -0.06f, 42.f}, {0.50f, -0.07f, 42.f}, {0.52f, -0.08f, 39.f}, {0.56f, -0.10f, 36.f},
    {0.61f, -0.13f, 33.f}, {0.66f, -0.16f, 30.f}, {0.73f, -0.20f, 27.f}, {0.80f, -0.23f, 26.f}, {0.87f, -0.27f, 25.f},
    {0.95f, -0.31f, 25.f}, {1.01f, -0.35f, 28.f}, {1.08f, -0.38f, 31.f}, {1.13f, -0.41f, 34.f}, {1.17f, -0.43f, 36.f},
    {1.21f, -0.44f, 37.f}, {1.22f, -0.45f, 38.f}, {1.22f, -0.45f, 38.f}};
constexpr At kGroundPath2[] = {
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.51f, -0.08f, 42.f}, {0.52f, -0.10f, 41.f}, {0.53f, -0.11f, 41.f},
    {0.53f, -0.11f, 41.f}, {0.53f, -0.11f, 41.f}, {0.53f, -0.11f, 41.f}, {0.53f, -0.11f, 41.f}, {0.53f, -0.11f, 41.f},
    {0.53f, -0.11f, 41.f}, {0.52f, -0.10f, 41.f}, {0.52f, -0.08f, 41.f}, {0.51f, -0.05f, 41.f}, {0.49f, -0.01f, 41.f},
    {0.48f, 0.03f, 41.f}, {0.47f, 0.06f, 41.f}, {0.46f, 0.08f, 41.f}, {0.46f, 0.09f, 41.f}, {0.46f, 0.10f, 41.f},
    {0.46f, 0.10f, 41.f}, {0.46f, 0.10f, 41.f}, {0.46f, 0.10f, 41.f}, {0.46f, 0.10f, 41.f}, {0.46f, 0.10f, 41.f},
    {0.46f, 0.10f, 41.f}, {0.46f, 0.10f, 43.f}, {0.45f, 0.13f, 53.f}, {0.45f, 0.16f, 64.f}, {0.44f, 0.18f, 72.f},
    {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f},
    {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f},
    {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f},
    {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f},
    {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 73.f}, {0.44f, 0.18f, 72.f}, {0.44f, 0.19f, 70.f}, {0.44f, 0.20f, 68.f},
    {0.44f, 0.22f, 65.f}, {0.44f, 0.24f, 62.f}, {0.45f, 0.26f, 60.f}, {0.46f, 0.28f, 59.f}, {0.48f, 0.30f, 61.f},
    {0.51f, 0.33f, 68.f}, {0.55f, 0.35f, 77.f}, {0.60f, 0.38f, 85.f}, {0.64f, 0.39f, 88.f}, {0.68f, 0.38f, 87.f},
    {0.71f, 0.34f, 84.f}, {0.75f, 0.30f, 80.f}, {0.79f, 0.27f, 76.f}, {0.83f, 0.26f, 73.f}, {0.86f, 0.27f, 72.f},
    {0.91f, 0.29f, 71.f}, {0.95f, 0.32f, 70.f}, {0.98f, 0.35f, 69.f}, {1.02f, 0.38f, 69.f}, {1.04f, 0.40f, 69.f},
    {1.05f, 0.40f, 69.f}};
constexpr At kTackleBack[] = {
    {0.61f, -1.59f, 6.f}, {0.59f, -1.58f, 6.f}, {0.56f, -1.49f, 6.f}, {0.51f, -1.54f, 22.f}, {0.45f, -1.20f, 33.f},
    {0.42f, -0.99f, 39.f}, {0.41f, -0.84f, 42.f}, {0.38f, -0.47f, 42.f}, {0.35f, -0.21f, 42.f}, {0.38f, -0.19f, 42.f},
    {0.41f, -0.24f, 42.f}, {0.46f, -0.31f, 42.f}, {0.51f, -0.35f, 42.f}, {0.53f, -0.25f, 42.f}, {0.57f, -0.12f, 42.f},
    {0.59f, -0.09f, 42.f}, {0.55f, -0.13f, 42.f}, {0.51f, -0.11f, 42.f}, {0.52f, -0.06f, 42.f}, {0.55f, -0.03f, 42.f},
    {0.58f, -0.05f, 42.f}, {0.58f, -0.06f, 42.f}, {0.58f, -0.06f, 42.f}, {0.58f, -0.05f, 42.f}, {0.58f, -0.06f, 42.f},
    {0.58f, -0.06f, 42.f}, {0.57f, -0.06f, 42.f}, {0.55f, -0.06f, 42.f}, {0.53f, -0.06f, 42.f}, {0.51f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}};
constexpr At kTackleBackLeft[] = {
    {-2.54f, -0.87f, -39.f}, {-2.44f, -0.90f, -39.f}, {-2.23f, -0.91f, -39.f}, {-1.93f, -1.02f, -23.f},
    {-1.60f, -0.81f, -12.f}, {-1.17f, -0.73f, -6.f}, {-0.67f, -0.73f, -3.f}, {0.06f, -0.49f, 10.f},
    {0.35f, -0.21f, 42.f}, {0.38f, -0.19f, 42.f}, {0.42f, -0.25f, 42.f}, {0.49f, -0.33f, 42.f}, {0.55f, -0.38f, 42.f},
    {0.56f, -0.29f, 42.f}, {0.60f, -0.15f, 42.f}, {0.62f, -0.13f, 42.f}, {0.61f, -0.17f, 42.f}, {0.63f, -0.13f, 42.f},
    {0.69f, -0.10f, 42.f}, {0.74f, -0.04f, 42.f}, {0.79f, -0.01f, 42.f}, {0.79f, -0.01f, 42.f}, {0.77f, 0.01f, 42.f},
    {0.75f, 0.02f, 42.f}, {0.73f, 0.02f, 42.f}, {0.70f, 0.01f, 42.f}, {0.67f, 0, 42.f}, {0.64f, -0.02f, 42.f},
    {0.61f, -0.03f, 42.f}, {0.58f, -0.04f, 42.f}, {0.56f, -0.05f, 42.f}, {0.54f, -0.05f, 42.f}, {0.52f, -0.06f, 42.f},
    {0.51f, -0.06f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}};
constexpr At kTackleBackRight[] = {
    {2.70f, 0.17f, 54.f}, {2.34f, 0.11f, 72.f}, {1.90f, 0.24f, 80.f}, {1.46f, 0.14f, 85.f}, {0.99f, 0.11f, 87.f},
    {0.46f, -0.06f, 69.f}, {0.35f, -0.17f, 42.f}, {0.38f, -0.20f, 42.f}, {0.41f, -0.25f, 42.f}, {0.44f, -0.33f, 42.f},
    {0.44f, -0.32f, 42.f}, {0.45f, -0.17f, 42.f}, {0.50f, -0.09f, 42.f}, {0.56f, -0.15f, 42.f}, {0.55f, -0.17f, 42.f},
    {0.54f, -0.12f, 42.f}, {0.55f, -0.06f, 42.f}, {0.57f, -0.03f, 42.f}, {0.57f, -0.02f, 42.f}, {0.57f, -0.01f, 42.f},
    {0.56f, 0, 42.f}, {0.55f, 0, 42.f}, {0.55f, -0.01f, 42.f}, {0.54f, -0.01f, 42.f}, {0.54f, -0.01f, 42.f},
    {0.54f, -0.02f, 42.f}, {0.52f, -0.04f, 42.f}, {0.51f, -0.05f, 42.f}, {0.51f, -0.06f, 42.f}, {0.50f, -0.06f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}};
constexpr At kTackleFront[] = {
    {-0.56f, 5.89f, -172.f}, {-0.54f, 5.60f, -172.f}, {-0.51f, 5.06f, -172.f}, {-0.48f, 4.28f, -164.f},
    {-0.43f, 3.67f, -151.f}, {-0.30f, 2.79f, -138.f}, {-0.22f, 2.05f, -138.f}, {-0.14f, 1.33f, -138.f},
    {-0.07f, 0.66f, -138.f}, {-0.13f, 0.13f, -119.f}, {-0.15f, -0.17f, -98.f}, {-0.15f, -0.22f, -84.f},
    {-0.15f, -0.29f, -69.f}, {0.07f, -0.39f, -25.f}, {0.38f, -0.22f, 24.f}, {0.49f, -0.19f, 41.f},
    {0.53f, -0.25f, 42.f}, {0.56f, -0.17f, 42.f}, {0.55f, -0.06f, 42.f}, {0.57f, -0.03f, 42.f}, {0.60f, -0.04f, 42.f},
    {0.62f, -0.04f, 42.f}, {0.58f, -0.05f, 42.f}, {0.53f, -0.06f, 42.f}, {0.51f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}};
constexpr At kTackleFrontLeft[] = {
    {-2.55f, 4.85f, -132.f}, {-2.44f, 4.61f, -132.f}, {-2.24f, 4.18f, -132.f}, {-1.91f, 3.44f, -125.f},
    {-1.63f, 2.86f, -108.f}, {-1.20f, 2.07f, -98.f}, {-0.88f, 1.41f, -98.f}, {-0.67f, 0.96f, -107.f},
    {-0.44f, 0.34f, -124.f}, {-0.36f, -0.06f, -110.f}, {-0.28f, -0.25f, -93.f}, {-0.24f, -0.26f, -80.f},
    {-0.18f, -0.35f, -57.f}, {0.16f, -0.39f, -7.f}, {0.38f, -0.18f, 34.f}, {0.41f, -0.19f, 41.f},
    {0.46f, -0.24f, 42.f}, {0.54f, -0.22f, 42.f}, {0.60f, -0.22f, 42.f}, {0.62f, -0.21f, 42.f}, {0.64f, -0.19f, 42.f},
    {0.67f, -0.15f, 42.f}, {0.62f, -0.13f, 42.f}, {0.57f, -0.10f, 42.f}, {0.53f, -0.08f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}};
constexpr At kTackleFrontRight[] = {
    {2.39f, 7.61f, 147.f}, {2.30f, 7.30f, 147.f}, {2.10f, 6.66f, 147.f}, {1.86f, 5.75f, 161.f}, {1.64f, 4.86f, 178.f},
    {1.39f, 3.99f, -179.f}, {1.11f, 3.29f, 180.f}, {0.84f, 2.61f, 178.f}, {0.61f, 1.83f, 176.f},
    {0.38f, 1.19f, -172.f}, {0.25f, 0.60f, -155.f}, {0.26f, 0.17f, -158.f}, {0.24f, -0.13f, -178.f},
    {0.20f, -0.18f, 168.f}, {0.21f, -0.22f, 153.f}, {0.03f, -0.32f, 109.f}, {-0.17f, -0.21f, 60.f},
    {-0.14f, -0.19f, 44.f}, {-0.11f, -0.25f, 42.f}, {-0.05f, -0.30f, 42.f}, {0.07f, -0.30f, 42.f},
    {0.21f, -0.24f, 42.f}, {0.33f, -0.14f, 42.f}, {0.46f, -0.02f, 42.f}, {0.61f, 0.03f, 42.f}, {0.65f, 0.02f, 42.f},
    {0.59f, 0, 42.f}, {0.59f, -0.02f, 42.f}, {0.61f, -0.04f, 42.f}, {0.60f, -0.07f, 42.f}, {0.58f, -0.10f, 42.f},
    {0.55f, -0.13f, 42.f}, {0.55f, -0.14f, 42.f}, {0.59f, -0.15f, 42.f}, {0.61f, -0.12f, 42.f}, {0.62f, -0.09f, 42.f},
    {0.57f, -0.07f, 42.f}, {0.52f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}};
constexpr At kTackleLeft[] = {
    {-3.68f, 2.69f, -84.f}, {-3.54f, 2.57f, -84.f}, {-3.29f, 2.35f, -84.f}, {-2.91f, 2.01f, -77.f},
    {-2.46f, 1.65f, -61.f}, {-1.96f, 1.39f, -48.f}, {-1.60f, 1.07f, -48.f}, {-1.24f, 0.66f, -48.f},
    {-0.82f, 0.18f, -48.f}, {-0.43f, -0.15f, -48.f}, {-0.25f, -0.32f, -48.f}, {-0.24f, -0.43f, -48.f},
    {-0.26f, -0.47f, -48.f}, {-0.18f, -0.49f, -46.f}, {0.01f, -0.51f, -36.f}, {0.18f, -0.53f, -23.f},
    {0.36f, -0.45f, -11.f}, {0.50f, -0.33f, 2.f}, {0.55f, -0.21f, 15.f}, {0.52f, -0.10f, 26.f}, {0.54f, 0, 34.f},
    {0.55f, 0.09f, 40.f}, {0.53f, 0.12f, 42.f}, {0.55f, 0.12f, 42.f}, {0.53f, 0.13f, 42.f}, {0.50f, 0.12f, 42.f},
    {0.46f, 0.12f, 42.f}, {0.44f, 0.11f, 42.f}, {0.45f, 0.11f, 42.f}, {0.48f, 0.12f, 42.f}, {0.54f, 0.12f, 42.f},
    {0.54f, 0.06f, 42.f}, {0.51f, 0.01f, 42.f}, {0.51f, -0.01f, 42.f}, {0.51f, -0.03f, 42.f}, {0.52f, -0.04f, 42.f},
    {0.51f, -0.03f, 42.f}, {0.49f, -0.04f, 42.f}, {0.49f, -0.06f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}};
constexpr At kTackleRight[] = {
    {3.87f, 4.70f, 93.f}, {3.71f, 4.36f, 93.f}, {3.40f, 3.89f, 93.f}, {2.95f, 3.31f, 93.f}, {2.41f, 2.87f, 99.f},
    {1.82f, 2.54f, 118.f}, {1.39f, 2.16f, 137.f}, {1.00f, 1.62f, 150.f}, {0.67f, 1.16f, 150.f}, {0.39f, 0.67f, 150.f},
    {0.16f, 0.24f, 149.f}, {0.10f, 0.01f, 128.f}, {0.20f, -0.07f, 92.f}, {0.30f, -0.19f, 64.f}, {0.34f, -0.32f, 49.f},
    {0.36f, -0.40f, 42.f}, {0.43f, -0.38f, 42.f}, {0.42f, -0.33f, 42.f}, {0.41f, -0.23f, 42.f}, {0.42f, -0.08f, 42.f},
    {0.45f, 0.04f, 42.f}, {0.50f, 0.05f, 42.f}, {0.53f, 0.01f, 42.f}, {0.56f, -0.02f, 42.f}, {0.58f, -0.06f, 42.f},
    {0.58f, -0.06f, 42.f}, {0.56f, -0.06f, 42.f}, {0.54f, -0.06f, 42.f}, {0.52f, -0.06f, 42.f}, {0.51f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f},
    {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}, {0.50f, -0.07f, 42.f}};

// One clip for the two of them: SECONDS of it are used, FULL is its length. END: where the suspect ends up, seen from
// where they stood (they're pulled about). HIT: when the officer reaches them.
struct Move
{
  const char *officer, *suspect;
  float seconds, full;
  const At* path;
  int count;
  At end;
  float hit;
};
#define CUFFING_PATH(p) p, int(sizeof(p) / sizeof(At))

constexpr Move kGrabs[] = {
    {"enter_back_att", "enter_back_vic", 0.967f, 0.967f, CUFFING_PATH(kBackPath), {0.06f, -0.04f, 0}, 0.5f},
    {"enter_front_att", "enter_front_vic", 1.6f, 1.6f, CUFFING_PATH(kFrontPath), {0.09f, -0.72f, -7.f}, 0.4f},
    {"enter_left_att", "enter_left_vic", 1.6f, 1.6f, CUFFING_PATH(kLeftPath), {0.74f, -0.35f, -90.f}, 0.5f},
    {"enter_right_att", "enter_right_vic", 1.367f, 1.367f, CUFFING_PATH(kRightPath), {-0.80f, -0.08f, 180.f}, 0.6f},
};
constexpr const char* kFrom[] = {"behind", "in front", "their left", "their right"};
constexpr Move kCuff = {"stand_arrest_v1_att", "stand_arrest_v1_vic", 6.033f, 6.033f, CUFFING_PATH(kCuffPath), {0.20f, -0.34f, -84.f}, 0};
constexpr float kCuffsOn = 3.0f; // their wrists come together behind them: from here on they're cuffed
constexpr float kReach = 1.9f;   // from no further off than this the officer takes hold of them

// Letting go of someone on their feet.
constexpr Move kLetGo = {"exit_release_att", "exit_release_vic", 1.5f, 1.5f, CUFFING_PATH(kLetGoPath), {0.65f, -0.14f, 77.f}, 0};
// The officer's hands on their wrists: a stretch of the cuffing, played slower, before the cuffs come off.
constexpr Move kWrists = {"stand_arrest_v1_att", "stand_arrest_v1_vic", 4.5f, 6.033f, kCuffPath, 46, {0, 0, 0}, 0};
constexpr float kWristsFrom = 3.6f, kWristsRate = 0.6f;
// Down onto the back of someone (only the officer's half is used: the suspect lies there already).
constexpr Move kKneel = {"enter_crouch_back_att", "enter_crouch_back_vic", 1.4f, 3.233f, kKneelPath, 15, {0, 0, 0}, 0.7f};
constexpr float kKneelsAt = 1.2f; // the officer's weight is on them: they're on their front by then
// Cuffed on the ground, up to where the officer is on their feet again (they'd stand about for five seconds more).
constexpr Move kGround[] = {
    {"prone_arrest_v1_att", "prone_arrest_v1_vic", 7.2f, 12.233f, CUFFING_PATH(kGroundPath1), {0, 0, 0}, 0},
    {"prone_arrest_v2_att", "prone_arrest_v2_vic", 7.5f, 11.333f, CUFFING_PATH(kGroundPath2), {0, 0, 0}, 0},
};
constexpr float kGroundCuffsOn = 3.2f;
constexpr float kGetUp = 2.933f; // up from their front with their hands cuffed (front_to_default)

#define CUFFING_TACKLE(n) "running_tackle_from_" n "_running_trans_arrest_att", "running_tackle_from_" n "_running_trans_arrest_vic"
constexpr Move kTackles[] = {
    {CUFFING_TACKLE("back"), 3.9f, 3.9f, CUFFING_PATH(kTackleBack), {-0.18f, 3.61f, -7.f}, 0.75f},
    {CUFFING_TACKLE("backleft_135"), 3.9f, 3.9f, CUFFING_PATH(kTackleBackLeft), {1.77f, 3.27f, -39.f}, 0.75f},
    {CUFFING_TACKLE("backright_135"), 3.2f, 3.2f, CUFFING_PATH(kTackleBackRight), {-2.16f, 2.87f, 29.f}, 0.6f},
    {CUFFING_TACKLE("front"), 3.3f, 3.3f, CUFFING_PATH(kTackleFront), {1.33f, 0.72f, -97.f}, 0.9f},
    {CUFFING_TACKLE("left_45"), 3.4f, 3.4f, CUFFING_PATH(kTackleFrontLeft), {1.33f, 0.72f, -97.f}, 0.85f},
    {CUFFING_TACKLE("right_45"), 4.533f, 4.533f, CUFFING_PATH(kTackleFrontRight), {-1.79f, 0.32f, 83.f}, 1.1f},
    {CUFFING_TACKLE("left"), 4.033f, 4.033f, CUFFING_PATH(kTackleLeft), {1.74f, 1.80f, -97.f}, 0.9f},
    {CUFFING_TACKLE("right"), 3.867f, 3.867f, CUFFING_PATH(kTackleRight), {-2.32f, 1.00f, 55.f}, 1.0f},
};
constexpr const char* kTackledFrom[] = {"behind", "behind, on their left", "behind, on their right", "in front",
                                        "in front, on their left", "in front, on their right", "their left", "their right"};
constexpr float kTackleReach = 3.f;

// Someone brought down by a dog falls as if tackled from the side it came from (where it is, seen from them).
inline int fallFrom(const At& by)
{
  const float a = std::atan2(by.x, by.y) * 57.29578f; // 0 ahead of them, 90 to their right
  const float s = std::fabs(a);
  if (s < 22.5f)
    return 3;
  if (s < 67.5f)
    return a < 0.f ? 4 : 5;
  if (s < 112.5f)
    return a < 0.f ? 6 : 7;
  if (s < 157.5f)
    return a < 0.f ? 1 : 2;
  return 0;
}

// Someone lying on the ground, rolled onto their front (gameplay@ai_getup@male_generic@enter@to_prone): the clip for the
// way they lie, from where in it they lie flat, where their hips are then in their own frame, and which way they lie.
struct Roll
{
  const char* name;
  float from, full;
  At hips; // (yaw: the way from their hips to their head)
};
constexpr Roll kRolls[] = {
    {"back_right_03", 0.4f, 3.333f, {0.05f, -0.02f, 7.f}}, // on their back
    {"front_03", 0.4f, 1.7f, {0.18f, -0.13f, 16.f}},       // on their front
    {"left_01", 0.4f, 2.533f, {-0.28f, -0.09f, -42.f}},    // right shoulder up
    {"right_02", 0.4f, 2.933f, {0.22f, 0.11f, 23.f}},      // left shoulder up
};
constexpr const char* kLying[] = {"on their back", "on their front", "on their left side", "on their right side"};
// All four end the same way, and the clips after them have the suspect lie a little differently in their frame: where that
// frame is, seen from the suspect once they've been rolled over.
constexpr At kRolled = {-0.106f, -0.192f, -7.f};

// The pat down: what the officer's hand reaches for, and from where. (The clips begin with the hand there.)
struct Pat
{
  const char *dict, *name;
  float full;
  At at;
};
#define CUFFING_FRONT(n) "gameplay@interaction_prop@looting@generic@sml_item@stand@unarmed@pocket@front@" n
#define CUFFING_LOW(n) "gameplay@interaction_prop@looting@container@vertical@sml_item@stand@unarmed@pocket@" n
constexpr Pat kReachOut = {CUFFING_FRONT("rh@high"), "lf_enter", 0.433f, {0.09f, -0.58f, 0}};
constexpr Pat kPats[] = {
    {CUFFING_FRONT("rh@high"), "lf_base", 3.533f, {0.09f, -0.58f, 0}},   // their right side, under the arm
    {CUFFING_FRONT("rh@mid"), "lf_base", 3.533f, {0.10f, -0.60f, 0}},    // the belt and the pocket
    {CUFFING_LOW("rh@low"), "single_lf_base", 3.167f, {0.34f, -0.66f, 16.f}},  // the leg
    {CUFFING_FRONT("rh@ground"), "lf_base", 4.067f, {0.30f, -0.68f, 22.f}}, // the ankle
    {CUFFING_FRONT("lh@high"), "lf_base", 3.733f, {-0.09f, -0.58f, 0}},  // and the left side
    {CUFFING_FRONT("lh@mid"), "lf_base", 3.733f, {-0.10f, -0.60f, 0}},
    {CUFFING_LOW("lh@low"), "single_lf_base", 4.167f, {-0.34f, -0.66f, -16.f}},
    {CUFFING_FRONT("lh@ground"), "lf_base", 4.167f, {-0.30f, -0.68f, -22.f}},
};
constexpr int kPatCount = int(sizeof(kPats) / sizeof(kPats[0]));
constexpr float kPatRate = 0.45f, kPatFor = 0.72f; // (seconds each; slower than the clip, or the hand is gone again)

inline float turn(float a) // to -180..180
{
  a = std::fmod(a + 180.f, 360.f);
  return (a < 0.f ? a + 360.f : a) - 180.f;
}

inline float ease(float s)
{
  s = std::max(0.f, std::min(1.f, s));
  return s * s * (3.f - 2.f * s);
}

// Where the officer is T seconds in.
inline At along(const Move& m, float t)
{
  const int last = m.count - 1;
  if (t >= m.seconds)
    return m.path[last];
  const float at = std::max(0.f, t) * 10.f;
  const int i = std::min(int(at), last - 1);
  const float span = i == last - 1 ? std::max(0.01f, m.seconds * 10.f - float(i)) : 1.f, k = std::min(1.f, (at - float(i)) / span);
  const At &a = m.path[i], &b = m.path[i + 1];
  return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, turn(a.yaw + turn(b.yaw - a.yaw) * k)};
}

// The same for an officer who wasn't where the clip has them (BASE) when it began, but at FROM: they come into it on the
// way, round the suspect and not through them. PLACE and FACING: how far along that they are, 0 to 1.
inline At along(const Move& m, float t, const At& from, const At& base, float place, float facing)
{
  constexpr float kDeg = 57.29578f;
  At r = along(m, t);
  const float over = 1.f - ease(place), is = std::hypot(r.x, r.y), was = std::hypot(from.x, from.y);
  const float off = std::max(is + (was - std::hypot(base.x, base.y)) * over, std::min({is, was, 0.35f}));
  const float way = (std::atan2(r.y, r.x) * kDeg + turn((std::atan2(from.y, from.x) - std::atan2(base.y, base.x)) * kDeg) * over) / kDeg;
  r.x = off * std::cos(way);
  r.y = off * std::sin(way);
  r.yaw = turn(r.yaw + turn(from.yaw - base.yaw) * (1.f - ease(facing)));
  return r;
}

// A point seen from someone at BASE, seen from where BASE is seen from.
inline At onto(const At& base, const At& p)
{
  const float r = base.yaw * 0.01745329f, c = std::cos(r), s = std::sin(r);
  return {base.x + p.x * c - p.y * s, base.y + p.x * s + p.y * c, turn(base.yaw + p.yaw)};
}

// The other way round: a point seen from where BASE is seen from, as someone at BASE sees it.
inline At into(const At& base, const At& p)
{
  const float r = -base.yaw * 0.01745329f, c = std::cos(r), s = std::sin(r), dx = p.x - base.x, dy = p.y - base.y;
  return {dx * c - dy * s, dx * s + dy * c, turn(p.yaw - base.yaw)};
}

// From one place to another, round the suspect. HOW FAR along: 0 to 1.
inline At come(const At& from, const At& to, float howFar)
{
  constexpr float kDeg = 57.29578f;
  const float k = ease(howFar), was = std::hypot(from.x, from.y), is = std::hypot(to.x, to.y);
  const float off = was + (is - was) * k, a = std::atan2(from.y, from.x) * kDeg;
  const float way = (a + turn(std::atan2(to.y, to.x) * kDeg - a) * k) / kDeg;
  return {off * std::cos(way), off * std::sin(way), turn(from.yaw + turn(to.yaw - from.yaw) * k)};
}

// The grabs, the one for the side the officer stands on first (ORDER: indexes into kGrabs).
inline void bySide(const At& officer, int order[4])
{
  float fit[4];
  const float d = std::max(0.01f, std::hypot(officer.x, officer.y));
  for (int i = 0; i < 4; ++i)
  {
    const At& a = kGrabs[i].path[0];
    order[i] = i;
    fit[i] = (a.x * officer.x + a.y * officer.y) / (d * std::hypot(a.x, a.y));
  }
  std::sort(order, order + 4, [&](int a, int b) { return fit[a] > fit[b]; });
}

// The tackle that fits an officer there, and how far into it to begin (*AT): -1 when none does (too far off, or facing
// away). What's left of the distance they make up on the way.
inline int tackleFrom(const At& officer, float* at)
{
  int best = -1;
  float least = 1e9f;
  if (std::hypot(officer.x, officer.y) > kTackleReach)
    return -1;
  for (int i = 0; i < int(sizeof(kTackles) / sizeof(kTackles[0])); ++i)
  {
    const Move& m = kTackles[i];
    for (float t = 0.f; t < m.hit - 0.25f; t += 0.1f)
    {
      const At a = along(m, t);
      const float miss = std::hypot(officer.x - a.x, officer.y - a.y), off = std::fabs(turn(officer.yaw - a.yaw));
      if (miss > 1.4f || off > 75.f || miss / (m.hit - t) > 3.f)
        continue;
      const float cost = miss + off / 90.f + 0.1f * t;
      if (cost < least)
        least = cost, best = i, *at = t;
    }
  }
  return best;
}

// Which way someone lying there is turned: ROLL 0 on their back, 180 on their front, plus: right shoulder up.
inline int rollFor(float roll)
{
  roll = turn(roll);
  return std::fabs(roll) < 50.f ? 0 : std::fabs(roll) > 130.f ? 1 : roll > 0.f ? 2 : 3;
}
} // namespace cuffing
