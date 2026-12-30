#pragma once

// Who won't talk once their rights are read: they ask for a lawyer, and that's the end of the questions. Plain logic with no
// game calls (questions.cpp). The same person always decides the same way.

#include <algorithm>
#include <cstdint>

namespace silentrules
{
// ATTITUDE: 0 calm, 1 nervous, 2 hostile. Whoever has been arrested a few times knows to keep quiet.
inline int odds(int attitude, int priors)
{
  return (attitude == 2 ? 55 : attitude == 1 ? 15 : 20) + std::min(3, std::max(0, priors)) * 5;
}
inline bool keepsQuiet(int attitude, int priors, uint64_t seed)
{
  return int(seed % 100) < odds(attitude, priors);
}
} // namespace silentrules
