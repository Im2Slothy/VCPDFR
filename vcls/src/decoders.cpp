// The decoders in third_party, kept apart: they take the longest to compile and never change.
#include "decode.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../third_party/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "../third_party/dr_flac.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_INTEGER_CONVERSION
#include "../third_party/stb_vorbis.c"

namespace decode
{
namespace
{
constexpr size_t kPiece = 4096; // frames

// READ(to, frames) gives how many frames it got.
template <class Read> bool all(Pcm* out, Read read)
{
  if (!out->channels || out->channels > 8 || out->rate < 4000 || out->rate > 400000)
    return false;
  const size_t most = size_t(kLongest * out->rate);
  std::vector<float> piece(kPiece * out->channels);
  size_t frames = 0;
  for (;;)
  {
    const size_t n = read(piece.data(), kPiece);
    if (!n)
      break;
    out->samples.insert(out->samples.end(), piece.begin(), piece.begin() + std::ptrdiff_t(n * out->channels));
    if ((frames += n) > most)
    {
      out->cut = true;
      break;
    }
  }
  return frames > 0;
}
}

bool mp3(const std::vector<uint8_t>& b, Pcm* out)
{
  drmp3 d;
  if (!drmp3_init_memory(&d, b.data(), b.size(), nullptr))
    return false;
  out->channels = d.channels, out->rate = d.sampleRate;
  const bool ok = all(out, [&](float* to, size_t n) { return size_t(drmp3_read_pcm_frames_f32(&d, n, to)); });
  drmp3_uninit(&d);
  return ok;
}

bool flac(const std::vector<uint8_t>& b, Pcm* out)
{
  drflac* const d = drflac_open_memory(b.data(), b.size(), nullptr);
  if (!d)
    return false;
  out->channels = d->channels, out->rate = d->sampleRate;
  const bool ok = all(out, [&](float* to, size_t n) { return size_t(drflac_read_pcm_frames_f32(d, n, to)); });
  drflac_close(d);
  return ok;
}

bool vorbis(const std::vector<uint8_t>& b, Pcm* out)
{
  int error = 0;
  stb_vorbis* const d = stb_vorbis_open_memory(b.data(), int(b.size()), &error, nullptr);
  if (!d)
    return false;
  const stb_vorbis_info i = stb_vorbis_get_info(d);
  out->channels = unsigned(i.channels), out->rate = i.sample_rate;
  const bool ok = all(out, [&](float* to, size_t n) {
    return size_t(stb_vorbis_get_samples_float_interleaved(d, i.channels, to, int(n) * i.channels));
  });
  stb_vorbis_close(d);
  return ok;
}
}
