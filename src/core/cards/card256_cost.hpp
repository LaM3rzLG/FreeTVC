// SPDX-License-Identifier: GPL-3.0-or-later
// The TVC256k++ MCU's times in ps, fitted to a real card (fw 0.24, 64K TVC): design/cards.md "MCU time".
#pragma once

#include <cstdint>

namespace freetvc::cost {

constexpr std::uint64_t ns(double v) { return static_cast<std::uint64_t>(v * 1000.0); }

inline constexpr std::uint64_t kCall = ns(200);  // any function, its chain entry included

// Pixels and lines
inline constexpr std::uint64_t kLineStart = ns(130);
inline constexpr std::uint64_t kStepX = ns(136);
inline constexpr std::uint64_t kStepY = ns(168);
inline constexpr std::uint64_t kStepXY = ns(153);
inline constexpr std::uint64_t kStepOutside = ns(64);  // clipped
inline constexpr std::uint64_t kDot = ns(118);
inline constexpr std::uint64_t kHlineDot = ns(180);  // an odd end of a line filled by bytes
inline constexpr std::uint64_t kHline = ns(276);
inline constexpr std::uint64_t kHlineByte = ns(0.93);
inline constexpr std::uint64_t kHline2c = ns(238);
inline constexpr std::uint64_t kHline2cByte = ns(2.5);
inline constexpr std::uint64_t kTriangleTest = ns(100);
inline constexpr std::uint64_t kTriangleSetup = ns(200);  // ❓ a 5-line triangle still comes out 25 % short
inline constexpr std::uint64_t kFloodLook = ns(44.4);
inline constexpr std::uint64_t kEllipseStep = ns(38);

// Pictures and text
inline constexpr std::uint64_t kBlockLine = ns(143);
inline constexpr std::uint64_t kBlockByte = ns(39.3);
inline constexpr std::uint64_t kBlockShiftedByte = ns(94.2);  // source and destination x of different parity
inline constexpr std::uint64_t kBlockPsramByte = ns(39);
inline constexpr std::uint64_t kSubImageLine = ns(422);
inline constexpr std::uint64_t kSubImagePixel = ns(98.8);
inline constexpr std::uint64_t kSubImagePsramPixel = ns(148.8);
inline constexpr std::uint64_t kClearByte = ns(1.9);
inline constexpr std::uint64_t kReplaceByte = ns(47.1);
inline constexpr std::uint64_t kChar = ns(194);
inline constexpr std::uint64_t kPrintOne = ns(550);  // 02h, on top of the character

// Memory
inline constexpr std::uint64_t kMoveChunk = ns(134);
inline constexpr std::uint64_t kMoveByte = ns(2.98);
inline constexpr std::uint64_t kMoveHeadByte = ns(2.2);  // more, for the first 16 bytes of a move
inline constexpr std::uint64_t kMoveShortByte = ns(2.4);  // more, in 0Bh (one length measured)
inline constexpr std::uint64_t kPsramChunk = ns(100);
inline constexpr std::uint64_t kPsramReadByte = ns(31.2);
inline constexpr std::uint64_t kPsramHeadByte = ns(8.8);  // more, for the first 256 bytes of 0Dh
inline constexpr std::uint64_t kPsramWriteByte = ns(27.9);
inline constexpr std::uint64_t kMapPageIn = ns(465'000);
inline constexpr std::uint64_t kMapPageOut = ns(414'800);
inline constexpr std::uint64_t kZx7Byte = ns(39);
inline constexpr std::uint64_t kMirrorRow2c = ns(183);  // horizontal, one of 21 lines
inline constexpr std::uint64_t kMirrorPair16c = ns(34.5);  // horizontal, two bytes swapped
inline constexpr std::uint64_t kFlipRows2c = ns(85);  // vertical, two lines swapped
inline constexpr std::uint64_t kFlipPair16c = ns(15.4);  // vertical, two bytes swapped
inline constexpr std::uint64_t kMathItem = ns(225);

// The pendrive (Card256Media::usb_timing), one pendrive measured
inline constexpr std::uint64_t kUsbSector = ns(8'600'000);
inline constexpr unsigned kUsbOpenSectors = 8;  // the last one is the file's first

}  // namespace freetvc::cost
