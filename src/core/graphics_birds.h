// MassBirds: [graphics] birds* read into a VanaBirds for the graphics (vanacore_gfx_set_birds), from apply_live. An include unit
// of graphics.cpp (its readers and globals are in scope), kept out of it for its length.

bool g_birds_on = false; // [graphics] birds, as apply_birds last read it

// a least and a most ([graphics] <key>.min and <key>.max, the /vana panel's two-pin sliders), each low to high, the least first
void birds_pins(const wchar_t* key, float lo_default, float hi_default, float low, float high, float* out)
{
    const std::wstring k(key);
    const float a = number((k + L".min").c_str(), lo_default, low, high), b = number((k + L".max").c_str(), hi_default, low, high);
    out[0] = std::min(a, b), out[1] = std::max(a, b);
}

// [graphics] birds=0|1 (MassBirds, experimental, off by default): flocks of the game's own bird (birds_assets.cpp: Eastern Adoulin's
// gull, read from the player's files) crossing the sky round the player from time to time (src/gfx/birds.c): gulls, now and then a
// swarm, geese in a V, birds of prey circling. birds.range (yalms from you they're all there by, 30 to 250: they come in faint
// from well past it), birds.brightness (0 to 3), birds.swarm (the share of flocks that are a swarm, 0 to 1); a least and a most
// each (.min, .max), picked between for each flock: birds.every (seconds from one flock to the next, 5 to 900, 45 to 200),
// birds.amount (birds to a flock, times each kind's own, 0.25 to 3), birds.size (0.25 to 4), birds.height (0.25 to 3),
// birds.speed (0.25 to 3); birds.circling (birds of prey too), birds.night (they fly at night too), birds.log (a line as each comes)
void apply_birds(When when)
{
    VanaBirds birds{};
    birds.enabled = flag(L"birds", false) ? 1 : 0;
    birds.range = number(L"birds.range", 120.0f, 30.0f, 250.0f);
    birds.brightness = number(L"birds.brightness", 1.0f, 0.0f, 3.0f);
    birds.swarm = number(L"birds.swarm", 0.25f, 0.0f, 1.0f);
    birds_pins(L"birds.every", 45.0f, 200.0f, 5.0f, 900.0f, birds.every);
    birds_pins(L"birds.amount", 0.75f, 1.25f, 0.25f, 3.0f, birds.amount);
    birds_pins(L"birds.size", 0.85f, 1.15f, 0.25f, 4.0f, birds.size);
    birds_pins(L"birds.height", 0.8f, 1.25f, 0.25f, 3.0f, birds.height);
    birds_pins(L"birds.speed", 0.85f, 1.15f, 0.25f, 3.0f, birds.speed);
    birds.circling = flag(L"birds.circling", true) ? 1 : 0;
    birds.night = flag(L"birds.night", false) ? 1 : 0;
    birds.log = flag(L"birds.log", false) ? 1 : 0;
    if ((birds.enabled != 0) != g_birds_on && when != When::Quiet)
        log::write(birds.enabled ? L"Graphics: Mass Birds on (birds)" : L"Graphics: Mass Birds off (birds)");
    g_birds_on = birds.enabled != 0;
    vanacore_gfx_set_birds(&birds);
    birds_assets::apply(g_birds_on, g_dir); // the bird, read once (it waits for the game's folder: track_focus calls again)
}
