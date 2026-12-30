#pragma once

// Which of the 904 speakers in Piper's libritts_r pack are used, chosen by measuring one sentence of each of the first few
// hundred: their pitch says man or woman (nobody in between), and Windows' speech recognition had to understand them.
#include <array>

namespace piper
{
constexpr std::array<int, 69> kMen{
    3, 7, 8, 19, 21, 22, 32, 34, 44, 51, 52, 53, 55, 58, 71, 72, 86, 90, 92, 97,
    104, 106, 110, 114, 116, 117, 121, 123, 124, 132, 134, 136, 145, 146, 151, 152, 156, 168, 173, 174,
    181, 183, 186, 187, 189, 191, 198, 199, 200, 201, 203, 204, 209, 217, 219, 222, 225, 227, 231, 232,
    233, 246, 253, 254, 256, 257, 259, 261, 264};
constexpr std::array<int, 45> kWomen{
    0, 2, 4, 10, 11, 12, 14, 17, 38, 45, 59, 62, 64, 77, 79, 80, 93, 103, 112, 118,
    125, 126, 129, 131, 138, 147, 154, 161, 162, 165, 178, 184, 192, 206, 220, 236, 237, 241, 242, 247,
    249, 250, 255, 262, 263};
// Nobody on the street has these.
constexpr int kDispatcher = 75, kOfficerMan = 48, kOfficerWoman = 169;
} // namespace piper
