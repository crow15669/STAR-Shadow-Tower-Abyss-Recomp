#include "star/button_icons.h"

#include "ps2_host_gamepads.h"
#include "ps2_runtime.h"
#include "star/live_settings.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

// STAR 2026-12-27 (a player's wish, issue 9): the button hints at the bottom of the game's menus and in its dialog
// boxes can show an Xbox controller's letters (button_icons), and follow the A/B switch (a_confirms: "OK" then stands
// beside the other of the two buttons).
//
// The game writes its hints as text ("(circle):OK (cross):QUIT"), one line of a table of texts, the four symbols
// ordinary characters of its font. Every text goes through one function, FUN_00188010(a0 = the text's label, a1 = its
// colour): it turns each character into Unicode, looks up the character's record in the font (FUN_00188910) and enters
// a rectangle with the record's place on one of the font's three sheets. Nothing else asks for a record. So before each
// such call the records of the four symbols are set: for a hint to the picture wanted, for any other text to the game's
// own (a number of items, "x 3", uses the same cross). Set before and never put back after: the call may switch
// threads, and what stands after it would not run then. A symbol is a button when a full-width colon follows it, or
// another symbol that has one ("(triangle)(cross):QUIT"): so are all of the disc's hints, and none of its other texts.
//
// The letters are drawings of our own (kArt), in the manner of the font's circled digits. They go into the third sheet,
// whose lower third is empty, in the game's memory: the game sends a sheet to the GS when a text needs it, and the
// hints' colon lies on the same sheet, so the letters cost nothing more to show. They are put there with the first text
// of all, whatever is chosen, so that they are on the sheet before the GS first gets it. Only a save state from before
// 2026-12-27, made in an open menu, has a sheet without them on the GS already: the game's own symbols stay until that
// sheet has been let go.
namespace star
{
    namespace
    {
        constexpr uint32_t kDrawLetters = 0x188010u;
        PS2Runtime::RecompiledFunction g_drawLetters = nullptr;

        // The font: the word at kFont leads to it. Half word 0x10: how many ranges; word 0x14: the ranges (6 bytes
        // each: the first character, the last, the first one's record); word 0x18: the records.
        constexpr uint32_t kFont = 0x2020C8u;
        struct Record
        {
            float left, top, right, bottom; // on the sheet, 0 to 1
            uint16_t bearing;               // (nothing in the game reads it: kOurs marks a record set here)
            uint16_t width, advance;        // in the font's pixels
            uint16_t sheet;
        };
        static_assert(sizeof(Record) == 0x18);
        constexpr uint16_t kOurs = 0x4000u;

        // The four symbols, by what they are in the game: OK, cancel, and the two others.
        enum Symbol
        {
            Circle,
            Cross,
            Triangle,
            Square,
            kSymbols
        };
        constexpr uint16_t kUnicode[kSymbols] = {0x25CBu, 0x00D7u, 0x25B3u, 0x25A1u};
        constexpr uint16_t kShiftJis[kSymbols] = {0x819Bu, 0x817Eu, 0x81A2u, 0x81A0u};
        constexpr uint16_t kColonUnicode = 0xFF1Au, kColonShiftJis = 0x8146u;

        // Their records as the game's font has them, for a save state that was loaded before any text was drawn: its
        // records may be ones set here (else they are read from the font: g_own).
        constexpr float bits(uint32_t value) { return std::bit_cast<float>(value); }
        std::array<Record, kSymbols> g_own = {{
            {bits(0x3ED06834u), bits(0x3E044221u), bits(0x3EE773BAu), bits(0x3E30582Cu), 2, 23, 22, 0},
            {bits(0x3EE6733Au), bits(0x3DB0582Cu), bits(0x3EF47A3Du), bits(0x3E044221u), 4, 13, 16, 0},
            {bits(0x3EA05028u), bits(0x3E044221u), bits(0x3EB75BAEu), bits(0x3E30582Cu), 2, 22, 22, 0},
            {bits(0x3E8C4623u), bits(0x3E044221u), bits(0x3EA05028u), bits(0x3E30582Cu), 3, 19, 21, 0},
        }};

        // The third sheet: a texture of the game's own kind (its record's address is the third word at kSheets).
        constexpr uint32_t kSheets = 0x48D350u;
        constexpr uint16_t kSheet = 2u;
        constexpr int kSheetSize = 512; // pixels a side, four bits each
        constexpr int kArtWide = 24, kArtTall = 22, kArtTop = 400;
        constexpr int artLeft(int index) { return 16 + index * 32; }
        constexpr float onSheet(int pixel) { return static_cast<float>(pixel) / static_cast<float>(kSheetSize); }

        // The letters, 0 (.) to f: A (bottom), B (right), X (left), Y (top).
        constexpr const char *kArt[kSymbols][kArtTall] = {
            { // A
                "..........3443..........",
                ".......6bffffffb6.......",
                ".....5dfa631136afd5.....",
                "....8fa2........2af8....",
                "...8f6......65....6f8...",
                "..5f6......2fe1....6f5..",
                "..da.......9ff4.....ad..",
                ".5f2......3fff9.....2f5.",
                ".9c.......bf7fd......c9.",
                ".c8......5f91ff2.....8c.",
                ".d8......de1.bf6.....8d.",
                ".c8.....7feddefb.....8c.",
                ".ab....1eeccccfe1....ba.",
                ".6f1...9f4....df4...1f6.",
                ".1e8..3fb.....9f9...8e1.",
                "..7f4.6f2.....5fa..4f7..",
                "...be3.1.......41.3eb...",
                "...1bf7..........7fb1...",
                ".....8fd73....37df8.....",
                "......29effddffe92......",
                ".........367763.........",
                "........................",
            },
            { // B
                "..........3443..........",
                ".......6bffffffb6.......",
                ".....5dfa631136afd5.....",
                "....8fa2........2af8....",
                "...8f6...43253....6f8...",
                "..5f6...2fffffa....6f5..",
                "..da....4fd8bff5....ad..",
                ".5f2....6fb..9f8....2f5.",
                ".9c.....7f9..cf7.....c9.",
                ".c8.....9fdbefe2.....8c.",
                ".d8.....affffff3.....8d.",
                ".c8.....cf524bfa.....8c.",
                ".ab.....df3..5fc.....ba.",
                ".6f1....ff2..9fa....1f6.",
                ".1e8...1ff58bff4....8e1.",
                "..7f4..2ffffff7....4f7..",
                "...be3..765872....3eb...",
                "...1bf7..........7fb1...",
                ".....8fd73....37df8.....",
                "......29effddffe92......",
                ".........367763.........",
                "........................",
            },
            { // X
                "..........3443..........",
                ".......6bffffffb6.......",
                ".....5dfa631136afd5.....",
                "....8fa2........2af8....",
                "...8f6..41......1.6f8...",
                "..5f6..4fc.....ae1.6f5..",
                "..da...1ef8...8fa...ad..",
                ".5f2....5ff4.7fb....2f5.",
                ".9c......9fd6fc1.....c9.",
                ".c8......1dffd2......8c.",
                ".d8.......6ff6.......8d.",
                ".c8......2dffe1......8c.",
                ".ab.....1cf5cfa......ba.",
                ".6f1....bf6.3ff6....1f6.",
                ".1e8...af8...7fe2...8e1.",
                "..7f4.4f9.....bf8..4f7..",
                "...be3.4......282.3eb...",
                "...1bf7..........7fb1...",
                ".....8fd73....37df8.....",
                "......29effddffe92......",
                ".........367763.........",
                "........................",
            },
            { // Y
                "..........3443..........",
                ".......6bffffffb6.......",
                ".....5dfa631136afd5.....",
                "....8fa2........2af8....",
                "...8f6.151......1.6f8...",
                "..5f6..7f9.....6f3.6f5..",
                "..da...4ff4...4fc1..ad..",
                ".5f2....9fd1.3ee2...2f5.",
                ".9c.....1df92de3.....c9.",
                ".c8......4ffdf5......8c.",
                ".d8.......9ff7.......8d.",
                ".c8.......3fe........8c.",
                ".ab.......4fd........ba.",
                ".6f1......5fb.......1f6.",
                ".1e8......7fa.......8e1.",
                "..7f4.....8f8......4f7..",
                "...be3....282.....3eb...",
                "...1bf7..........7fb1...",
                ".....8fd73....37df8.....",
                "......29effddffe92......",
                ".........367763.........",
                "........................",
            },
        };
        // The letter at the place of each symbol, on both controllers: Circle (right) B, Cross (bottom) A, Triangle
        // (top) Y, Square (left) X.
        constexpr int kLetter[kSymbols] = {1, 0, 3, 2};

        template <class T>
        T read(const uint8_t *ram, uint32_t at)
        {
            T value;
            std::memcpy(&value, ram + at, sizeof(value));
            return value;
        }
        constexpr uint32_t kRamSize = 0x02000000u;
        uint32_t address(const uint8_t *ram, uint32_t at) { return read<uint32_t>(ram, at) & 0x1FFFFFFFu; }
        bool inRam(uint32_t at, uint32_t size) { return at >= 0x00100000u && at < kRamSize && size <= kRamSize - at; }

        // The address of a character's record, as FUN_00188910 finds it; 0 for none.
        uint32_t recordOf(const uint8_t *ram, uint16_t character)
        {
            const uint32_t font = address(ram, kFont);
            if (!inRam(font, 0x1Cu))
                return 0u;
            const uint32_t ranges = address(ram, font + 0x14u), records = address(ram, font + 0x18u);
            int low = 0, high = static_cast<int>(read<uint16_t>(ram, font + 0x10u)) - 1;
            if (high < 0 || !inRam(ranges, static_cast<uint32_t>(high + 1) * 6u))
                return 0u;
            while (low <= high)
            {
                const int middle = (low + high) / 2;
                const uint32_t range = ranges + static_cast<uint32_t>(middle) * 6u;
                const uint16_t first = read<uint16_t>(ram, range), last = read<uint16_t>(ram, range + 2u);
                if (character < first)
                    high = middle - 1;
                else if (character > last)
                    low = middle + 1;
                else
                {
                    const uint32_t number = static_cast<uint32_t>(read<uint16_t>(ram, range + 4u)) + character - first;
                    const uint32_t record = records + number * 0x18u;
                    return inRam(record, 0x18u) ? record : 0u;
                }
            }
            return 0u;
        }

        // Whether the label's text is a button hint. Its text: the word at 0x28, of the half word at 0x10 (bytes of
        // Shift-JIS, or characters if the half word at 0x12 is 1: Unicode already).
        bool isHint(const uint8_t *ram, uint32_t label)
        {
            if (!inRam(label, 0x2Cu))
                return false;
            const uint32_t text = address(ram, label + 0x28u), length = read<uint16_t>(ram, label + 0x10u);
            const uint16_t form = read<uint16_t>(ram, label + 0x12u);
            if (length == 0u || form > 1u || !inRam(text, length * 2u))
                return false;
            const uint16_t(&symbols)[kSymbols] = form == 1u ? kUnicode : kShiftJis;
            const uint16_t colon = form == 1u ? kColonUnicode : kColonShiftJis;
            bool symbol = false; // the character before was one of the four
            for (uint32_t at = 0; at < length;)
            {
                uint16_t character;
                if (form == 1u)
                    character = read<uint16_t>(ram, text + at++ * 2u);
                else
                {
                    const uint8_t first = ram[text + at++];
                    const bool two = (first >= 0x81u && first <= 0x9Fu) || first >= 0xE0u;
                    character = two && at < length ? static_cast<uint16_t>(first << 8 | ram[text + at++]) : first;
                }
                if (character == 0u)
                    return false;
                if (symbol && character == colon)
                    return true;
                symbol = std::find(std::begin(symbols), std::end(symbols), character) != std::end(symbols);
            }
            return false;
        }

        bool g_lettersReady = false; // the letters are on the sheet, and the GS has no older one
        bool g_oldSheet = false;     // the GS got the sheet before the letters were on it

        // The drawings as the sheet has its pixels: two to a byte, the left one in the low half, each the number of
        // one of the sheet's 16 colours (white, more or less see-through): the nearest to the drawing's shade.
        // alphas: how solid each colour is, 255 = fully.
        using Pixels = std::array<std::array<std::array<uint8_t, kArtWide / 2>, kArtTall>, kSymbols>;
        const Pixels &drawings(const std::array<uint8_t, 16> &alphas)
        {
            static std::array<uint8_t, 16> madeFor{}; // (the game thread only)
            static Pixels made{};
            static bool any = false;
            if (any && madeFor == alphas)
                return made;
            uint8_t nearest[16]{};
            for (int shade = 0; shade < 16; ++shade)
                for (int colour = 1; colour < 16; ++colour)
                {
                    const auto away = [&](int of) { return std::abs(alphas[static_cast<size_t>(of)] - shade * 17); };
                    if (away(colour) < away(nearest[shade]))
                        nearest[shade] = static_cast<uint8_t>(colour);
                }
            for (size_t letter = 0; letter < kSymbols; ++letter)
                for (size_t y = 0; y < kArtTall; ++y)
                    for (size_t x = 0; x < kArtWide; x += 2)
                    {
                        const auto pixel = [&](size_t across)
                        {
                            const char drawn = kArt[letter][y][across];
                            return nearest[drawn == '.' ? 0 : drawn <= '9' ? drawn - '0' : drawn - 'a' + 10];
                        };
                        made[letter][y][x / 2] = static_cast<uint8_t>(pixel(x) | pixel(x + 1) << 4);
                    }
            madeFor = alphas;
            any = true;
            return made;
        }

        // The letters onto the third sheet, in the game's memory. The sheet's record (0x30 bytes): word 0x10 leads to
        // a word that leads to the font's file, half word 0x20 is its number there, half word 0x22 its place on the
        // GS (-1: it is not there). In the file 0x50 bytes a picture: word 0x18 and word 0x34 lead to the packets
        // that send its pixels and its 16 colours, each with 0x80 bytes of settings before the data.
        void putLetters(uint8_t *ram)
        {
            const uint32_t sheet = address(ram, kSheets + kSheet * 4u);
            if (!inRam(sheet, 0x30u))
                return;
            const uint32_t holder = address(ram, sheet + 0x10u);
            const uint32_t file = inRam(holder, 4u) ? address(ram, holder) + read<uint32_t>(ram, sheet + 0x24u) : 0u;
            const uint32_t entry = file + read<uint16_t>(ram, sheet + 0x20u) * 0x50u;
            if (!inRam(file, 0x50u) || !inRam(entry, 0x50u))
                return;
            const uint32_t pixels = file + read<uint32_t>(ram, entry + 0x18u);
            const uint32_t colours = file + read<uint32_t>(ram, entry + 0x34u);
            constexpr uint32_t kSheetBytes = kSheetSize * kSheetSize / 2;
            if (!inRam(pixels, 0x80u + kSheetBytes) || !inRam(colours, 0x80u + 64u))
                return;
            // (a picture of just these measures: its last setting says that 0x2000 times 16 bytes follow, the
            // colours' 4 times)
            if ((read<uint32_t>(ram, pixels + 0x70u) & 0x7FFFu) != 0x2000u ||
                (read<uint32_t>(ram, colours + 0x70u) & 0x7FFFu) != 4u)
                return;
            std::array<uint8_t, 16> alphas;
            for (uint32_t colour = 0; colour < 16u; ++colour)
                alphas[colour] = ram[colours + 0x80u + colour * 4u + 3u];
            const Pixels &wanted = drawings(alphas);
            bool changed = false;
            for (int letter = 0; letter < kSymbols; ++letter)
                for (int y = 0; y < kArtTall; ++y)
                {
                    const auto &row = wanted[static_cast<size_t>(letter)][static_cast<size_t>(y)];
                    const int pixel = (kArtTop + y) * kSheetSize + artLeft(letter);
                    uint8_t *const place = ram + pixels + 0x80u + static_cast<uint32_t>(pixel / 2);
                    if (std::memcmp(place, row.data(), row.size()) == 0)
                        continue;
                    std::memcpy(place, row.data(), row.size());
                    changed = true;
                }
            const bool onGs = read<int16_t>(ram, sheet + 0x22u) != -1;
            if (changed && onGs)
                g_oldSheet = true;
            else if (!onGs)
                g_oldSheet = false;
            g_lettersReady = !g_oldSheet;
        }

        void setRecords(uint8_t *ram, uint32_t label)
        {
            uint32_t at[kSymbols];
            Record now[kSymbols];
            bool ours = false;
            for (int i = 0; i < kSymbols; ++i)
            {
                at[i] = recordOf(ram, kUnicode[i]);
                if (at[i] == 0u)
                    return;
                now[i] = read<Record>(ram, at[i]);
                ours = ours || (now[i].bearing & kOurs) != 0u;
            }
            if (!ours)
                for (int i = 0; i < kSymbols; ++i)
                    g_own[static_cast<size_t>(i)] = now[i];
            putLetters(ram);

            const bool hint = isHint(ram, label);
            const bool swapped = hint && live().aConfirms.load(std::memory_order_relaxed);
            bool xbox = false;
            if (hint && g_lettersReady)
            {
                using ps2_host_gamepads::Style;
                const int icons = live().buttonIcons.load(std::memory_order_relaxed);
                const Style style = ps2_host_gamepads::styleNow(0); // (the controller that plays)
                // (a Steam Deck's buttons have the same letters at the same places)
                xbox = icons == 2 || (icons == 0 && (style == Style::Xbox || style == Style::Steam));
            }
            for (int i = 0; i < kSymbols; ++i)
            {
                const int shown = !swapped ? i : i == Circle ? Cross : i == Cross ? Circle : i;
                Record wanted = g_own[static_cast<size_t>(shown)];
                if (xbox)
                {
                    const int left = artLeft(kLetter[shown]);
                    wanted = {onSheet(left), onSheet(kArtTop), onSheet(left + kArtWide), onSheet(kArtTop + kArtTall),
                              0u, kArtWide, kArtWide - 1, kSheet};
                }
                if (xbox || shown != i)
                    wanted.bearing |= kOurs;
                if (std::memcmp(&now[i], &wanted, sizeof(wanted)) != 0)
                    std::memcpy(ram + at[i], &wanted, sizeof(wanted));
            }
        }

        void drawLettersHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            setRecords(rdram, getRegU32(ctx, 4) & 0x1FFFFFFFu);
            g_drawLetters(rdram, ctx, runtime); // nothing after the call
        }
    }

    void installButtonIcons(PS2Runtime &runtime)
    {
        if (!runtime.hasFunction(kDrawLetters))
            return;
        g_drawLetters = runtime.lookupFunction(kDrawLetters);
        const bool placed = runtime.replaceFunction(kDrawLetters, &drawLettersHook);
        std::printf("[STAR] button icons: %s\n", placed ? "in place" : "NOT in place");
    }
}
