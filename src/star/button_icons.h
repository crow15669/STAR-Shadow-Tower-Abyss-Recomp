#pragma once

// STAR 2026-12-27: the button hints of the game's menus, for the controller in hand (button_icons.cpp).

class PS2Runtime;

namespace star
{
    // Wraps the game's text drawing; after loadELF, before run.
    void installButtonIcons(PS2Runtime &runtime);
}
