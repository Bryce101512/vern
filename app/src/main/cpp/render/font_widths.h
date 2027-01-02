// Written by tools/font/build.py. Do not edit.
#pragma once

namespace vern {

inline constexpr int kLetters = 100, kLetterColumns = 16, kLetterRows = 8;  // the first is a space; after the tilde: a degree sign, a pointer, a dot, arrows up and down
inline constexpr float kLetterCell = 1.28000f;   // width and height of a letter's square, in ems
inline constexpr float kLetterFoot = 0.34560f;   // from the bottom of the square up to the line the letters stand on
inline constexpr float kCapHeight = 0.72750f;
inline constexpr float kLetterWidth[kLetters] = {0.2520f, 0.3213f, 0.5230f, 0.6436f, 0.6504f, 1.0044f, 0.6626f, 0.3257f, 0.3730f, 0.3730f, 0.5396f, 0.6729f, 0.3189f, 0.4654f, 0.3189f, 0.3789f, 0.6597f, 0.4229f, 0.6230f, 0.6362f, 0.6660f, 0.6289f, 0.6396f, 0.5762f, 0.6402f, 0.6396f, 0.3189f, 0.3291f, 0.6729f, 0.6729f, 0.6729f, 0.5435f, 0.9990f, 0.7275f, 0.6592f, 0.7368f, 0.7222f, 0.6055f, 0.5879f, 0.7490f, 0.7456f, 0.2769f, 0.5796f, 0.7031f, 0.5654f, 0.9224f, 0.7593f, 0.7686f, 0.6450f, 0.7730f, 0.6523f, 0.6504f, 0.6602f, 0.7359f, 0.7275f, 1.0200f, 0.7197f, 0.7134f, 0.6523f, 0.3730f, 0.3789f, 0.3730f, 0.4814f, 0.4693f, 0.3511f, 0.5742f, 0.6240f, 0.5825f, 0.6240f, 0.5913f, 0.3887f, 0.6255f, 0.6123f, 0.2617f, 0.2617f, 0.5693f, 0.2617f, 0.9004f, 0.6118f, 0.6089f, 0.6240f, 0.6240f, 0.3970f, 0.5493f, 0.3530f, 0.6123f, 0.5869f, 0.8394f, 0.5689f, 0.5884f, 0.5659f, 0.4546f, 0.3589f, 0.4546f, 0.6729f, 0.4580f, 0.6306f, 0.7155f, 0.8814f, 0.8814f};

}  // namespace vern
