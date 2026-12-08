// chatfont.cpp's, at its end inside namespace vanacore::chatfont: what the texts True Font draws whole (labeltext.cpp) take from
// an area's font as built. Whether a main menu label the game squeezes is drawn at the font's full size, and the area's soft
// shadow (<area>.font.shadow) as a picture of its own, made as each letter's is for the letters laid one by one
// (chatfont_wide.h add_glyph: shadow_cut), to go under the text.

bool label_fixed()
{
    return g_label_fixed;
}

bool area_shadow(int area, Shadow& shadow)
{
    if (area < 0 || area >= kAreas)
        return false;
    const Want& want = g_built[area];
    const float sx = g_built_sx[area], sy = g_built_sy[area];
    if (!want.on || want.none || !want.shadow || !(want.shadow_opacity > 0.0f) || !(sx > 0.0f) || !(sy > 0.0f))
        return false;
    shadow.blur = want.shadow_blur * sy;
    shadow.thick = want.shadow_thick * sy;
    shadow.x = static_cast<int>(std::lround(want.shadow_x * sx));
    shadow.y = static_cast<int>(std::lround(want.shadow_y * sy));
    shadow.opacity = want.shadow_opacity;
    return true;
}

bool shadow_picture(int area, const std::wstring& text, std::vector<std::uint32_t>& pixels, int& width, int& height, int& x, int& y,
                    const text::Sprite* edge)
{
    Shadow sh;
    if (!area_shadow(area, sh) || text.empty())
        return false;
    // the letters as the area's are made (style_of), fatter by the shadow's thickness, blurred and moved
    text::Style fat = style_of(g_built[area], g_built_sy[area]);
    fat.stroke = static_cast<int>(std::ceil(sh.thick)), fat.exact_stroke = sh.thick;
    text::Sprite letters;
    letters.set(text, fat);
    const Cut c = shadow_cut(letters, edge, 0.0f, sh.blur, sh.x, sh.y, sh.opacity, edge != nullptr ? g_built[area].outline_opacity : 0.0f);
    if (c.w <= 0 || c.h <= 0)
        return false;
    // (the cut's ink is white with its coverage, premultiplied: the shadow is black with that coverage, straight alpha)
    pixels.resize(c.ink.size());
    for (std::size_t i = 0; i < c.ink.size(); ++i)
        pixels[i] = c.ink[i] & 0xFF000000u;
    width = c.w, height = c.h;
    x = static_cast<int>(std::lround(c.x)), y = static_cast<int>(std::lround(c.y));
    return true;
}
