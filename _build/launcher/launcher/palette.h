// Rock Band 4 Launcher's palette: every color the launcher draws, by name (the names are the same in every game).
// Rock Band Blitz Launcher's neutrals (after RB2Recomp's launcher, MIT, Gustavo Garcia); a night-blue ground to match
// the art (art/background.svg, a stage under its lights) and a warm stage-light amber accent.

#pragma once

#include "ui/color.h"

namespace ui::col {

inline constexpr ImU32 kBackground = Hex(0x0A0F1C);   // the art's ground
inline constexpr ImU32 kCard = Hex(0x18161D);
inline constexpr ImU32 kCardRaised = Hex(0x1E1B24);
inline constexpr ImU32 kChip = Hex(0x24212B);
inline constexpr ImU32 kField = Hex(0x24212B);
inline constexpr ImU32 kFieldBorder = Hex(0x302C38);
inline constexpr ImU32 kTrack = Hex(0x2C2833);
inline constexpr ImU32 kOutline = Hex(0x302C38);
inline constexpr ImU32 kDashed = Hex(0x3C3746);
inline constexpr ImU32 kGlyph = Hex(0x1E1B24);
inline constexpr ImU32 kText = Hex(0xEEEDF1);
inline constexpr ImU32 kTextSoft = Hex(0xCBC8D3);
inline constexpr ImU32 kTextMuted = Hex(0xACA8B6);
inline constexpr ImU32 kLabel = Hex(0x96929F);
inline constexpr ImU32 kTextDim = Hex(0x83808D);
inline constexpr ImU32 kAccent = Hex(0xFF9A2E);
inline constexpr ImU32 kAccentLight = Hex(0xFFC27A);
inline constexpr ImU32 kOnAccent = Hex(0x2B1604);
inline constexpr ImU32 kGlyphOnAccent = kOnAccent;
inline constexpr ImU32 kAccentTint = Hex(0x2C221E);   // the accent at 0.14 over kBackground
inline constexpr ImU32 kDonate = Hex(0xEF5B4C);
inline constexpr ImU32 kOnDonate = Hex(0x1F0605);
inline constexpr ImU32 kDonateIcon = kOnDonate;
inline constexpr ImU32 kSuccess = Hex(0x5BC489);
inline constexpr ImU32 kSuccessTint = Hex(0x1B3A2A);
inline constexpr ImU32 kError = Hex(0xF07B6B);
inline constexpr ImU32 kErrorTint = Hex(0x3A1F1C);
inline constexpr ImU32 kGlyphA = Hex(0x5BC489);
inline constexpr ImU32 kGlyphB = Hex(0xF07B6B);
inline constexpr ImU32 kGlyphX = Hex(0x6AA6F2);
inline constexpr ImU32 kGlyphY = Hex(0xE8C547);

inline constexpr ImU32 kNoticeTint = Hex(0x17281F);
inline constexpr ImU32 kScrollbarActive = Hex(0x4C4756);

inline constexpr ImU32 kHeader = Hex(0x0C0A10, 224);
inline constexpr ImU32 kFooter = Hex(0x0C0A10, 240);
inline constexpr ImU32 kHairline = Hex(0xFFFFFF, 20);
inline constexpr ImU32 kPanel = Hex(0x141218, 237);
inline constexpr ImU32 kPanelChip = Hex(0xFFFFFF, 26);
inline constexpr ImU32 kPanelTrack = Hex(0xFFFFFF, 31);
inline constexpr ImU32 kBumper = Hex(0xFFFFFF, 31);
inline constexpr ImU32 kOnBumper = Hex(0xCBC8D3);
inline constexpr ImU32 kTabText = Hex(0xACA8B6);
inline constexpr ImU32 kTabActive = Hex(0xFFFFFF);
inline constexpr ImU32 kFocus = Hex(0xFFFFFF);
inline constexpr ImU32 kDim = Hex(0x05080F);
inline constexpr ImU32 kHintBumper = Hex(0xFFFFFF, 36);
inline constexpr ImU32 kOnHintBumper = Hex(0xE6E6EA);
inline constexpr ImU32 kOnGlyphA = Hex(0x06210F);
inline constexpr ImU32 kOnGlyphB = Hex(0x2A0B06);
inline constexpr ImU32 kOnGlyphX = Hex(0x061A33);
inline constexpr ImU32 kOnGlyphY = Hex(0x2A2205);
inline constexpr ImU32 kGhostFill = Hex(0x0C0A10, 179);
inline constexpr ImU32 kGhostBorder = Hex(0xFFFFFF, 46);

// The board's glass (launcher 4.0, GXNova's shell): dark panels over the art, the veil under a dialog.
inline constexpr ImU32 kGlass = Hex(0x0C0A10, 140);
inline constexpr ImU32 kGlassCard = Hex(0x141218, 168);
inline constexpr ImU32 kGlassDark = Hex(0x07060B, 190);
inline constexpr ImU32 kGlassPanel = Hex(0x141218, 214);
inline constexpr ImU32 kVeil = Hex(0x05080F, 200);

inline constexpr float kRoundness = 1.0f;

}  // namespace ui::col
