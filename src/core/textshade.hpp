#pragma once

// The soft shadow (<area>.font.shadow) under a text True Font draws whole (listtext.cpp, macrotext.cpp, chattabs.cpp,
// chatline.cpp, the Status window's and the Target window's names): its picture made once by chatfont::shadow_picture, as each
// letter's is for the letters laid one by one (chatfont_wide.h add_glyph), and kept in the drawer's own cache while it's drawn.
// labeltext.cpp draws its labels' the same way (its draw_shade).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "chatfont.hpp"
#include "text.hpp"
#include "textcache.hpp"

namespace vanacore::textshade {

// `shown`'s soft shadow in `area` (null while the area has none, or it's empty): `style` the text's font as its area has it,
// which tells a cache's pictures apart (its colour isn't: the cursor's gold has the same shadow as white)
template <std::size_t N>
text::Made* get(text::MadeCache<N>& cache, int area, const std::wstring& shown, const text::Style& style)
{
    chatfont::Shadow soft;
    if (shown.empty() || !chatfont::area_shadow(area, soft))
        return nullptr;
    text::Style font = style;
    font.color[0] = font.color[1] = font.color[2] = 0.0f, font.color[3] = 1.0f;
    const typename text::MadeCache<N>::Extra extra = {soft.blur, soft.thick, static_cast<float>(soft.x), static_cast<float>(soft.y),
                                                      soft.opacity, static_cast<float>(area)};
    text::Made& made = cache.get(shown, font, extra, [&](std::vector<std::uint32_t>& pixels, int& w, int& h, int& x, int& y) {
        return chatfont::shadow_picture(area, shown, pixels, w, h, x, y);
    });
    return made.any ? &made : nullptr;
}

// Where a text's soft shadow goes: its area (VANA_FONT_*), the text's pen start and baseline (the drawn pixels), how many times
// its area's own size the text is drawn, its opacity (the text's), and the part of it to draw (Sprite::draw's crop; null all)
struct Place {
    int area = 0;
    int pen_x = 0, base_y = 0;
    float scale = 1.0f, opacity = 1.0f;
    const text::Crop* crop = nullptr;
};

// Where `made`'s top left goes for a text placed `at`
inline int left(const text::Made& made, const Place& at)
{
    return at.pen_x + static_cast<int>(std::lround(static_cast<float>(made.x) * at.scale));
}
inline int top(const text::Made& made, const Place& at)
{
    return at.base_y + static_cast<int>(std::lround(static_cast<float>(made.y) * at.scale));
}

// `shown`'s soft shadow drawn under its text (before it), placed `at`
template <std::size_t N>
void draw(void* device, text::MadeCache<N>& cache, const std::wstring& shown, const text::Style& style, const Place& at)
{
    text::Made* made = get(cache, at.area, shown, style);
    if (made == nullptr || !made->sprite.upload(device))
        return;
    made->sprite.draw(device, left(*made, at), top(*made, at), at.opacity, at.scale, text::Wave{}, at.crop);
}

} // namespace vanacore::textshade
