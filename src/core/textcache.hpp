#pragma once

// The pictures of texts drawn whole through True Font each frame (labeltext.cpp, macrotext.cpp): each made once and kept
// while it's drawn, the least lately used giving way to a new one, all let go when the device changes.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "text.hpp"

namespace vanacore::text {

template <std::size_t N> class SpriteCache {
public:
    // The picture of `text` in `style`, made now unless one is kept.
    Sprite& get(const std::wstring& text, const Style& style)
    {
        Kept* oldest = &kept_[0];
        for (Kept& k : kept_) {
            if (k.used != 0 && k.text == text && k.style == style) {
                k.used = stamp_;
                return k.sprite;
            }
            if (k.used < oldest->used)
                oldest = &k;
        }
        oldest->sprite.set(text, style);
        oldest->text = text, oldest->style = style, oldest->used = stamp_;
        return oldest->sprite;
    }

    // A new draw on `device`: the pictures are let go when it's another device than the last draw's.
    void begin(void* device)
    {
        if (device != device_) {
            for (Kept& k : kept_)
                k.sprite.release();
            device_ = device;
        }
        ++stamp_;
    }

private:
    struct Kept {
        Sprite sprite;
        std::wstring text;
        Style style;
        unsigned used = 0; // the draw it was last used in, 0 never
    };
    Kept kept_[N];
    unsigned stamp_ = 0;
    void* device_ = nullptr;
};

// A picture made from a text that isn't the text itself (its soft shadow: labeltext.cpp), with where its top-left stands from
// the text's pen start and baseline (the screen's pixels); `any` false when there's none to draw
struct Made {
    Sprite sprite;
    int x = 0, y = 0;
    bool any = false;
};

// Made pictures, each made once by its maker and kept while it's drawn, as SpriteCache's: told apart by the text, its style
// and what else the maker goes by (`extra`: a shadow's blur, place...)
template <std::size_t N> class MadeCache {
public:
    using Extra = std::array<float, 6>;

    // The picture for `text` in `style` with `extra`, made now unless one is kept: `make(pixels, width, height, x, y)` fills
    // a straight-alpha ARGB picture and its place, false for none
    template <typename Make> Made& get(const std::wstring& text, const Style& style, const Extra& extra, Make make)
    {
        Kept* oldest = &kept_[0];
        for (Kept& k : kept_) {
            if (k.used != 0 && k.extra == extra && k.text == text && k.style == style) {
                k.used = stamp_;
                return k.made;
            }
            if (k.used < oldest->used)
                oldest = &k;
        }
        std::vector<std::uint32_t> pixels;
        int width = 0, height = 0;
        Made& made = oldest->made;
        made.any = make(pixels, width, height, made.x, made.y) && width > 0 && height > 0;
        if (made.any)
            made.sprite.set_image(std::move(pixels), width, height);
        oldest->text = text, oldest->style = style, oldest->extra = extra, oldest->used = stamp_;
        return made;
    }

    // A new draw on `device`: the pictures are let go when it's another device than the last draw's.
    void begin(void* device)
    {
        if (device != device_) {
            for (Kept& k : kept_)
                k.made.sprite.release();
            device_ = device;
        }
        ++stamp_;
    }

private:
    struct Kept {
        Made made;
        std::wstring text;
        Style style;
        Extra extra = {};
        unsigned used = 0; // the draw it was last used in, 0 never
    };
    Kept kept_[N];
    unsigned stamp_ = 0;
    void* device_ = nullptr;
};

} // namespace vanacore::text
