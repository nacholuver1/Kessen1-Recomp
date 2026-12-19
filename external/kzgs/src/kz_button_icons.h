// Redrawn controller button icons for Kessen I's HUD sheet. Our own shapes and lettering; no game art.
// SPDX-License-Identifier: GPL-3.0+
#pragma once

#include <cstdint>

// Kessen I keeps its button pictures (face buttons, D-pad, L1 R1 L2 R2) on the battle HUD's 512x256 4-bit sheet
// (TW 9, TH 8; PCSX2 texture hash below), together with the HUD's words and digits, and draws it with about a dozen
// palettes. The replacement is 4 times larger: the sheet's own pixels (each repeated) everywhere, except the icon
// rectangles, which are drawn anew in the colours the current palette gives them. Words and digits stay identical,
// unless the battle HUD setting is on (hud != 0): then the lettering cells listed in kz_button_icons.cpp are redrawn too
// (corners and steps rounded, palette indices kept). One sheet, one build per palette, one hook for both settings.
constexpr uint64_t kKzIconSheetHash = 0x285cffb8c53d94f6ull;
// The battle unit panel's words and digits: another static 512x256 sheet (TBP 0x3840), handled by the same hook when battle_hud is sharp.
constexpr uint64_t kKzPanelSheetHash = 0x72495fb895ccc3fcull;
constexpr int kKzIconSheetWidth = 512, kKzIconSheetHeight = 256, kKzIconScale = 4;

enum KzButtonIcons : int
{
	kKzIconsOriginal = 0,
	kKzIconsPlayStation = 1,
	kKzIconsXbox = 2,
};

// src: the decoded sheet (RGBA8, R in the low byte), 512x256, `srcPitch` pixels per row.
// dst: 2048x1024 pixels. style: 0 (icons untouched), kKzIconsPlayStation or kKzIconsXbox.
// hud, idx: hud != 0 redraws the lettering; idx is the sheet's palette indices, 512x256 bytes, pitch 512 (needed then).
void kzDrawButtonSheet(const uint32_t* src, int srcPitch, uint32_t* dst, int style, int hud, const uint8_t* idx);
void kzDrawPanelSheet(const uint32_t* src, int srcPitch, uint32_t* dst, const uint8_t* idx); // the panel sheet 4x larger, its word and digit cells rounded (no icons)
void kzDrawPanelWords(const uint32_t* src, int srcPitch, const uint8_t* idx, uint32_t* dst); // the panel sheet: its word and digit cells only; dst already holds the repeated sheet
void kzDrawHudWords(const uint32_t* src, int srcPitch, const uint8_t* idx, uint32_t* dst); // the lettering only; dst already holds the repeated sheet

// The style in use (any thread sets it; the GS thread reads it), and the sheet's identity for the renderer.
void KzSetButtonIconStyle(int style);
int KzButtonIconStyle();
uint32_t KzButtonIconChanges(); // how often it has changed: textures built before a change must go
bool KzIsButtonSheet(uint64_t texHash);
bool KzIsPanelSheet(uint64_t texHash);
