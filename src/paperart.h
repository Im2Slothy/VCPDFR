#pragma once

// Sets a newspaper's front page as it would be printed: Windows' own serif fonts drawn into a picture (GDI). No game calls:
// the tests print one to a file.

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include <windows.h>

namespace paperart
{
constexpr int kW = 1000, kH = 1290;
// Where the lead story's photograph goes (halftone, put on top when it's drawn).
constexpr int kPhotoX = 48, kPhotoY = 366, kPhotoW = 580, kPhotoH = 330;

struct Story
{
  std::string head, text;
};
struct Edition
{
  std::string name, strip;     // the masthead; the line under it (left|middle|right)
  Story lead;                  // the biggest, with the photograph
  std::string caption;
  std::vector<Story> more;     // up to two under it
  std::string aside;           // the box at the side: its title
  std::vector<std::string> notes;
};
struct Page
{
  std::vector<uint32_t> bgra; // kW x kH
  bool ok = false;
};

namespace detail
{
inline std::wstring wide(const std::string& s)
{
  std::wstring w(size_t(std::max(0, MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0))), L'\0');
  if (!w.empty())
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], int(w.size()));
  return w;
}
struct Press
{
  HDC dc;
  std::vector<HFONT> fonts;
  HFONT font(const wchar_t* face, int px, int weight, bool italic = false)
  {
    HFONT f = CreateFontW(-px, 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_ROMAN, face);
    fonts.push_back(f);
    SelectObject(dc, f);
    return f;
  }
  int width(const std::wstring& s)
  {
    SIZE z{};
    GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &z);
    return z.cx;
  }
  int p_space(int n) { return width(L" ") * n; }
  int line()
  {
    TEXTMETRICW m{};
    GetTextMetricsW(dc, &m);
    return m.tmHeight;
  }
  void rule(int x, int y, int w, int h, COLORREF c = RGB(30, 28, 26))
  {
    RECT r{x, y, x + w, y + h};
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
  }
  std::vector<std::wstring> wrap(const std::wstring& s, int w)
  {
    std::vector<std::wstring> out;
    std::wstring now, word;
    auto put = [&] {
      if (word.empty())
        return;
      const std::wstring with = now.empty() ? word : now + L" " + word;
      if (!now.empty() && width(with) > w)
        out.push_back(now), now = word;
      else
        now = with;
      word.clear();
    };
    for (wchar_t c : s)
      if (c == L' ')
        put();
      else
        word += c;
    put();
    if (!now.empty())
      out.push_back(now);
    return out;
  }
  // Text in a column, both edges straight (but for the last line). Returns where the next thing goes; nothing under BOTTOM.
  int column(const std::string& s, int x, int y, int w, int bottom, bool straight = true, float lead = 1.0f)
  {
    const std::vector<std::wstring> lines = wrap(wide(s), w);
    const int h = int(float(line()) * lead);
    for (size_t i = 0; i < lines.size() && y + h <= bottom; ++i, y += h)
    {
      const int gaps = int(std::count(lines[i].begin(), lines[i].end(), L' ')), left = w - width(lines[i]);
      if (straight && i + 1 < lines.size() && gaps > 0 && left > 0 && left / gaps < p_space(3))
        SetTextJustification(dc, left, gaps);
      TextOutW(dc, x, y, lines[i].c_str(), int(lines[i].size()));
      SetTextJustification(dc, 0, 0);
    }
    return y;
  }
  void middle(const std::wstring& s, int x, int y, int w) { TextOutW(dc, x + (w - width(s)) / 2, y, s.c_str(), int(s.size())); }
  // The biggest size a headline fits its room at.
  int headline(const std::string& s, int x, int y, int w, int most, int least, int rows, const wchar_t* face, bool centred, int room = 0)
  {
    const std::wstring t = wide(s);
    std::vector<std::wstring> lines;
    for (int px = most; px >= least; px -= 2)
    {
      font(face, px, FW_BOLD);
      lines = wrap(t, w);
      bool fits = int(lines.size()) <= rows;
      for (const std::wstring& l : lines)
        fits = fits && width(l) <= w;
      if (fits)
        break;
    }
    const int h = int(float(line()) * 0.9f);
    if (room > int(lines.size()) * h)
      y += (room - int(lines.size()) * h) / 2;
    for (const std::wstring& l : lines)
    {
      centred ? middle(l, x, y, w) : void(TextOutW(dc, x, y, l.c_str(), int(l.size())));
      y += h;
    }
    return y;
  }
};
} // namespace detail

inline Page print(const Edition& e)
{
  Page out;
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = kW, bi.bmiHeader.biHeight = -kH, bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 32;
  void* bits = nullptr;
  HDC dc = CreateCompatibleDC(nullptr);
  HBITMAP bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
  if (!bmp || !bits)
  {
    if (dc)
      DeleteDC(dc);
    return out;
  }
  HGDIOBJ old = SelectObject(dc, bmp);
  detail::Press p{dc, {}};
  p.rule(0, 0, kW, kH, RGB(255, 255, 255));
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(24, 22, 20));
  const int L = 48, R = kW - 48, W = R - L;
  const wchar_t *const serif = L"Times New Roman", *const slab = L"Georgia";
  // Masthead
  p.headline(e.name, L, 34, W, 112, 60, 1, serif, true);
  p.rule(L, 154, W, 5), p.rule(L, 162, W, 1);
  p.font(slab, 18, FW_NORMAL);
  {
    std::vector<std::wstring> cell(1);
    for (wchar_t c : detail::wide(e.strip))
      if (c == L'|')
        cell.emplace_back();
      else
        cell.back() += c;
    cell.resize(3);
    TextOutW(dc, L, 170, cell[0].c_str(), int(cell[0].size()));
    p.middle(cell[1], L, 170, W);
    TextOutW(dc, R - p.width(cell[2]), 170, cell[2].c_str(), int(cell[2].size()));
  }
  p.rule(L, 200, W, 1);
  // The lead: headline over the whole width, photograph, text beside and under it
  p.headline(e.lead.head, L, 202, W, 128, 44, 1, serif, true, 146);
  p.rule(L, 352, W, 1);
  p.rule(kPhotoX, kPhotoY, kPhotoW, kPhotoH, RGB(255, 255, 255));
  p.rule(kPhotoX - 1, kPhotoY - 1, kPhotoW + 2, 1), p.rule(kPhotoX - 1, kPhotoY + kPhotoH, kPhotoW + 2, 1);
  p.rule(kPhotoX - 1, kPhotoY, 1, kPhotoH), p.rule(kPhotoX + kPhotoW, kPhotoY, 1, kPhotoH);
  p.font(slab, 17, FW_NORMAL, true);
  p.column(e.caption, kPhotoX, kPhotoY + kPhotoH + 8, kPhotoW, kPhotoY + kPhotoH + 32, false);
  const int cx = kPhotoX + kPhotoW + 24, cw = R - cx;
  p.font(serif, 28, FW_NORMAL);
  p.column(e.lead.text, cx, kPhotoY - 6, cw, kPhotoY + kPhotoH + 34, true, 0.98f);
  // Under it: two stories and the box
  const int top = kPhotoY + kPhotoH + 46, bottom = kH - 44;
  p.rule(L, top, W, 3);
  const int boxW = 292, colW = (W - boxW - 2 * 28);
  int y = top + 14;
  const size_t n = std::min<size_t>(2, e.more.size());
  for (size_t i = 0; i < n; ++i)
  {
    const int end = n == 2 && i == 0 ? top + (bottom - top) / 2 : bottom;
    y = p.headline(e.more[i].head, L, y, colW, 54, 28, 1, serif, false) + 8;
    p.font(serif, 26, FW_NORMAL);
    const int half = (colW - 24) / 2;
    // Two columns, shared evenly
    const std::vector<std::wstring> all = p.wrap(detail::wide(e.more[i].text), half);
    const size_t first = (all.size() + 1) / 2;
    const int h = p.line();
    for (size_t k = 0; k < all.size(); ++k)
    {
      const int ly = y + int(k < first ? k : k - first) * h;
      if (ly + h > end)
        continue;
      const int gaps = int(std::count(all[k].begin(), all[k].end(), L' ')), left = half - p.width(all[k]);
      if (k + 1 < all.size() && gaps > 0 && left > 0 && left / gaps < p.p_space(3))
        SetTextJustification(dc, left, gaps);
      TextOutW(dc, k < first ? L : L + half + 24, ly, all[k].c_str(), int(all[k].size()));
      SetTextJustification(dc, 0, 0);
    }
    y = std::max(y + int(first) * h + 16, n == 2 && i == 0 ? end : 0);
    if (n == 2 && i == 0)
      p.rule(L, y - 8, colW, 1), y += 6;
  }
  const int bx = R - boxW;
  p.rule(bx - 28, top + 14, 1, bottom - top - 14);
  p.font(slab, 21, FW_BOLD);
  int by = p.column(e.aside, bx, top + 14, boxW, bottom, false) + 4;
  p.rule(bx, by, boxW, 2), by += 10;
  p.font(serif, 24, FW_NORMAL);
  for (const std::string& s : e.notes)
  {
    const int need = int(p.wrap(detail::wide(s), boxW).size()) * p.line();
    if (by + need > bottom)
      break;
    by = p.column(s, bx, by, boxW, bottom, false) + 8;
    p.rule(bx, by, 60, 1), by += 9;
  }
  GdiFlush();
  // Ink on newsprint: a little uneven, a fold across the middle.
  out.bgra.resize(size_t(kW) * kH);
  const uint32_t* in = static_cast<const uint32_t*>(bits);
  uint32_t grain = 0x9E3779B9u;
  for (int yy = 0; yy < kH; ++yy)
    for (int xx = 0; xx < kW; ++xx)
    {
      grain ^= grain << 13, grain ^= grain >> 17, grain ^= grain << 5;
      const float g = float(int(grain & 15u) - 7) * 0.45f;
      const uint32_t s = in[size_t(yy) * kW + xx];
      const float ink = 1.f - float((s >> 8) & 0xFFu) / 255.f;
      const int fold = std::abs(yy - kH / 2);
      const float shade = 1.f - (fold < 26 ? 0.055f * (1.f - float(fold) / 26.f) : 0.f) - 0.05f * float(std::max(0, 40 - std::min(std::min(xx, kW - 1 - xx), std::min(yy, kH - 1 - yy)))) / 40.f;
      auto mix = [&](float paper, float black) { return uint32_t(std::max(0.f, std::min(255.f, (paper + (black - paper) * ink * 0.94f + g) * shade))); };
      out.bgra[size_t(yy) * kW + xx] = 0xFF000000u | (mix(236, 26) << 16) | (mix(229, 24) << 8) | mix(212, 22);
    }
  SelectObject(dc, GetStockObject(SYSTEM_FONT));
  for (HFONT f : p.fonts)
    DeleteObject(f);
  SelectObject(dc, old);
  DeleteObject(bmp);
  DeleteDC(dc);
  out.ok = true;
  return out;
}
} // namespace paperart
