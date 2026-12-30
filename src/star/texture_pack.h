#pragma once

#include <filesystem>
#include <string>

// STAR 2026-12-30: HD textures, after players asked (issue 8): a PCSX2 texture pack made for this game, unpacked into
// the "textures" folder next to the program, in any folders of its own. The renderer is PCSX2's and draws a pack as
// PCSX2 does; this is only the folder, whether a pack is in it (the switch, options.cpp hd_textures, shows only then)
// and telling the renderer.
namespace star::texture_pack
{
    // The folder to look in (main.cpp, once, at the start). Empty: none (a hidden test run without STAR_TEXTURES).
    void setFolder(const std::filesystem::path &folder);
    // Looks into the folder and remembers what it found: true with at least one texture in it. Ends at the first one.
    bool look();
    // What the last look found. (any thread)
    bool installed();
    // Whether the renderer takes a file of this name for a texture: "<hash>[-<hash>][-r<size>]-<bits>.png" or ".dds".
    bool isTextureName(const std::string &file);
    // The pack drawn, or the game's own textures; at once, also while playing. Nothing without a pack. (any thread)
    void show(bool on);
}
