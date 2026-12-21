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

#include <cstdint>
#include <vector>

#include "../OutPacket.h"

namespace ms {
// Packet which sends a message to general chat.
// Opcode: GENERAL_CHAT(49)
class GeneralChatPacket : public OutPacket {
public:
    GeneralChatPacket(const std::string &message, bool show) :
        OutPacket(OutPacket::Opcode::GENERAL_CHAT) {
        write_string(message);
        write_byte(show);
    }
};

class MultiChatPacket : public OutPacket {
public:
    MultiChatPacket(int8_t mode,
                    const std::vector<int32_t> &recipients,
                    const std::string &message) :
        OutPacket(OutPacket::Opcode::MULTI_CHAT) {
        write_byte(mode);
        write_byte(static_cast<int8_t>(recipients.size()));

        for (int32_t recipient : recipients) {
            write_int(recipient);
        }

        write_string(message);
    }
};

class WhisperPacket : public OutPacket {
public:
    WhisperPacket(const std::string &recipient, const std::string &message) :
        OutPacket(OutPacket::Opcode::WHISPER) {
        write_byte(0x06);
        write_string(recipient);
        write_string(message);
    }
};

class SpouseChatPacket : public OutPacket {
public:
    SpouseChatPacket(const std::string &recipient, const std::string &message) :
        OutPacket(OutPacket::Opcode::SPOUSE_CHAT) {
        write_string(recipient);
        write_string(message);
    }
};
}  // namespace ms