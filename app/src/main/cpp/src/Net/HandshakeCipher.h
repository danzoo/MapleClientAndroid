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
#pragma once

#include <cstddef>
#include <cstdint>

#ifndef PACKET_KEY
#define PACKET_KEY 0U
#endif

namespace ms {
// XORs the hello handshake with a SplitMix64 keystream derived from the build-time
// PacketKey, matching the server's HandshakeCipher.
class HandshakeCipher {
public:
    static void encrypt(int8_t *bytes, size_t length, uint32_t key);
    static void decrypt(int8_t *bytes, size_t length, uint32_t key) {
        encrypt(bytes, length, key);
    }

private:
    static uint64_t mask_word(uint32_t key, uint64_t block);
};
}  // namespace ms
