// The names over characters' heads: [graphics] nameplates* read into g_names, g_nameplates_fix, g_nameplates_spaced and
// g_nameplate_gap, from apply_live. An include unit of graphics.cpp (its readers and globals are in scope), as graphics_rain.h is.

static void read_names(When when)
{
    // nameplates=stretched (game, off) | fix (fixed) | spaced; nameplates.gap: spaced's gap between
    // letters, in the font's pixels
    const std::wstring nameplates = read(L"graphics", L"nameplates", L"spaced");
    const wchar_t* const mode = nameplates.c_str();
    const bool stretched = _wcsicmp(mode, L"stretched") == 0 || _wcsicmp(mode, L"game") == 0 || _wcsicmp(mode, L"off") == 0;
    const bool fixed = _wcsicmp(mode, L"fix") == 0 || _wcsicmp(mode, L"fixed") == 0;
    if (!stretched && !fixed && _wcsicmp(mode, L"spaced") != 0)
        log::write(L"Graphics: nameplates=%ls isn't stretched, fix or spaced; spaced", mode);
    g_nameplates_fix = !stretched;
    const std::wstring gap_text = read(L"graphics", L"nameplates.gap", L"3");
    wchar_t* gap_end = nullptr;
    float gap = std::wcstof(gap_text.c_str(), &gap_end);
    if (gap_end == gap_text.c_str() || *gap_end != L'\0' || !(gap >= -8 && gap <= 16)) {
        log::write(L"Graphics: nameplates.gap=%ls isn't a number from -8 to 16; 3", gap_text.c_str());
        gap = 3.0f;
    }
    g_nameplates_spaced = !stretched && !fixed;
    g_nameplate_gap = gap;
    g_names.hide_own = flag(L"nameplates.hideown", false);
    g_names.hide_players = flag(L"nameplates.hideplayers", false);
    g_names.hide_npcs = flag(L"nameplates.hidenpcs", false);
    g_names.hide_monsters = flag(L"nameplates.hidemonsters", false);
    g_names.hide_trusts = flag(L"nameplates.hidetrusts", false);
    g_names.hide_pets = flag(L"nameplates.hidepets", false);
    g_names.hide_party = flag(L"nameplates.hideparty", false);
    g_names.hide_alliance = flag(L"nameplates.hidealliance", false);
    g_names.bazaar = flag(L"nameplates.bazaar", true);
    g_names.linkshell = flag(L"nameplates.linkshell", true);
    g_names.mastery = flag(L"nameplates.mastery", true);
    g_names.gm = flag(L"nameplates.gm", true); // staff's GM icons as CatsEyeXI's pictures (assets\gm), 0 the game's
    gmicons::enable(g_names.gm);               // ... and the Target window's mark of a GM
    g_names.gm_size = number(L"nameplates.gm.size", 1.25f, 0.5f, 3.0f);
    g_names.gm_x = number(L"nameplates.gm.x", 0.0f, -100.0f, 100.0f);
    g_names.gm_y = number(L"nameplates.gm.y", -2.0f, -100.0f, 100.0f);
    // nameplates.stars.style=game | one | small: the job master's three stars as the game draws them, only the big middle one, or three small ones
    const std::wstring star_style = read(L"graphics", L"nameplates.stars.style", L"game");
    g_names.star_style = nameplates::StarStyle::game;
    if (_wcsicmp(star_style.c_str(), L"one") == 0)
        g_names.star_style = nameplates::StarStyle::one;
    else if (_wcsicmp(star_style.c_str(), L"small") == 0)
        g_names.star_style = nameplates::StarStyle::tiny;
    else if (_wcsicmp(star_style.c_str(), L"game") != 0)
        log::write(L"Graphics: nameplates.stars.style=%ls isn't game, one or small; game", star_style.c_str());
    g_names.size = number(L"nameplates.size", 1.0f, 0.25f, 4.0f);
    g_names.smooth = flag(L"nameplates.smooth", true);
    g_names.distance = number(L"nameplates.distance", 100.0f, 0.0f, 100.0f) / 100.0f;
    g_names.order = flag(L"nameplates.order", true);
    g_names.blink = flag(L"nameplates.blink", true); // 0: the target's name doesn't pulse
    g_names.pearl_x = number(L"nameplates.pearl.x", 38.0f, -100.0f, 100.0f);
    g_names.pearl_y = number(L"nameplates.pearl.y", -1.0f, -100.0f, 100.0f);
    g_names.pearl_size = number(L"nameplates.pearl.size", 0.45f, 0.1f, 2.0f);
    // the bazaar bag from where and how big the pearl's settings make it
    g_names.bazaar_x = number(L"nameplates.bazaar.x", 4.0f, -100.0f, 100.0f);
    g_names.bazaar_y = number(L"nameplates.bazaar.y", -7.0f, -100.0f, 100.0f);
    g_names.bazaar_size = number(L"nameplates.bazaar.size", 1.0f, 0.25f, 4.0f);
    // nameplates.pearl.shape=16:9 | 4:3 | game | <w:h>: the pearl's and the bag's width over their height on the screen, the same in any window (game: as the game draws them, stretching with the window)
    const std::wstring pearl_shape = read(L"graphics", L"nameplates.pearl.shape", L"16:9");
    g_names.pearl_shape = 16.0f / 9.0f;
    if (_wcsicmp(pearl_shape.c_str(), L"game") == 0)
        g_names.pearl_shape = 0.0f;
    else if (const float shape = parse_shape(pearl_shape); shape > 0.0f)
        g_names.pearl_shape = shape;
    else
        log::write(L"Graphics: nameplates.pearl.shape=%ls isn't game or a shape (16:9); 16:9", pearl_shape.c_str());
    g_names.centre = flag(L"nameplates.center", true);
    g_names.characters_only = flag(L"nameplates.characteronly", true);
    g_names.plate_x = number(L"nameplates.plate.x", 0.0f, -100.0f, 100.0f);
    g_names.plate_y = number(L"nameplates.plate.y", 0.0f, -100.0f, 100.0f);
    g_names.name_x = number(L"nameplates.name.x", 0.0f, -100.0f, 100.0f);
    g_names.name_y = number(L"nameplates.name.y", 0.0f, -100.0f, 100.0f);
    g_names.stars_x = number(L"nameplates.stars.x", 1.0f, -100.0f, 100.0f);
    g_names.stars_y = number(L"nameplates.stars.y", 20.0f, -100.0f, 100.0f);
    g_names.stars_spacing = number(L"nameplates.stars.spacing", 40.0f, 0.0f, 200.0f) / 100.0f; // percent of the game's
    g_names.stars_size = number(L"nameplates.stars.size", 0.65f, 0.25f, 3.0f);
    g_names.players = colour(L"nameplates.color.players");
    g_names.npcs = colour(L"nameplates.color.npcs");
    g_names.monsters = colour(L"nameplates.color.monsters");
    g_names.claimed = colour(L"nameplates.color.claimed");
    g_names.mine = colour(L"nameplates.color.mine");
    g_names.trusts = colour(L"nameplates.color.trusts");
    g_names.pets = colour(L"nameplates.color.pets");
    // nameplates.font=game | sharp: the letters as VanaCore's own text (nameplates.family, .bold, .italic, .uppercase, .fontsize,
    // .textspacing), at the screen's pixels; with Direct3D 12 the names are drawn over the scene at the size it's shown (names_native)
    // (not [client] truefont.disable's: that's the interface's areas alone; the names and damage numbers keep their own
    // switches, 2026-11-09)
    const std::wstring font = read(L"graphics", L"nameplates.font", L"game");
    g_names.sharp = _wcsicmp(font.c_str(), L"sharp") == 0;
    if (_wcsicmp(font.c_str(), L"sharp") != 0 && _wcsicmp(font.c_str(), L"game") != 0)
        log::write(L"Graphics: nameplates.font=%ls isn't game or sharp; game", font.c_str());
    // its font, as every True Font area's: its own, else the default font ([client] truefont.family)
    const std::wstring family = read(L"graphics", L"nameplates.family"), standard = read(L"client", L"truefont.family");
    g_names.family = !family.empty() ? family : !standard.empty() ? standard : L"Segoe UI";
    g_names.bold = flag(L"nameplates.bold", true);
    g_names.italic = flag(L"nameplates.italic", false);
    g_names.upper = flag(L"nameplates.uppercase", false);
    // nameplates.fontsize: the interface's pixels, as every True Font area's; unset, nameplates.textsize's (the old Text size,
    // times the game's letters) times 18 px, about the same
    g_names.font_size = number(L"nameplates.fontsize", std::round(18.0f * number(L"nameplates.textsize", 1.0f, 0.5f, 2.0f)), 4.0f, 64.0f);
    g_names.text_spacing = number(L"nameplates.textspacing", 0.0f, -8.0f, 16.0f);
    g_names.trace = number(L"nameplates.trace", 0.0f, 0.0f, 60.0f);
    // nameplates.framegen=0: frame generation's frames have the names where the game's next frame has them, as before
    g_names.framegen = flag(L"nameplates.framegen", true);
    // at startup, before scripts\boot.txt can load the Nameplate plugin: held off if VanaCore will draw the names (apply
    // decides again each frame)
    if (when == When::Startup)
        nameplates::hold_plugin(g_nameplates_fix, g_nameplates_spaced, g_names);
}
