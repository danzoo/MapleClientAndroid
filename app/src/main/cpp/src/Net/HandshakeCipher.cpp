//	This file is part of the continued Journey MMORPG client
//	Copyright (C) 2015-2019  Daniel Allendorf, Ryan Payton
//
//	This program is free software: you can redistribute it and/or modify
//	it under the terms of the GNU Affero General Public License as published by
//	the Free Software Foundation, either version 3 of the License, or
//	(at your option) any later version.
//
//	This program is distributed in the hope that it will be useful,
//	but WITHOUT ANY WARRANTY; without even the implied warranty of
//	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//	GNU Affero General Public License for more details.
//
//	You should have received a copy of the GNU Affero General Public License
//	along with this program.  If not, see <https://www.gnu.org/licenses/>.
#include "HandshakeCipher.h"

namespace ms {
uint64_t HandshakeCipher::mask_word(uint32_t key, uint64_t block) {
    uint64_t z = static_cast<uint64_t>(key) + 0x9E3779B97F4A7C15ULL * block;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void HandshakeCipher::encrypt(int8_t *bytes, size_t length, uint32_t key) {
    for (size_t i = 0; i < length; i++) {
        const uint64_t word = mask_word(key, static_cast<uint64_t>(i >> 3));
        const uint8_t mask = static_cast<uint8_t>(word >> ((i & 7) * 8));
        bytes[i] = static_cast<int8_t>(static_cast<uint8_t>(bytes[i]) ^ mask);
    }
}
}  // namespace ms
