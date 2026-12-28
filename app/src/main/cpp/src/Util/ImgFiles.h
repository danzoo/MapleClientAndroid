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
#include <string>

#include "../Error.h"
#include "glfm.h"

namespace ms::ImgFiles {
// Debug accepts Data as a directory of loose .img files or a STORE-only ZIP file.
// Release requires the ZIP file. The selected backend is fixed for this process;
// init checks that its UI tree is usable by the rest of the client. data_key is
// the key from the login server's hello handshake for the obfuscated release ZIP.
Error init(GLFMDisplay *pApp, std::uint32_t data_key = 0);

// True when startup must wait for the hello handshake before opening packaged Data:
// an archive file is present and its ZIP header records may be obfuscated with its key.
// A loose Data directory needs no network and keeps working offline.
bool zip_needs_key();

// Records the app's writable directory without loading any game files. Startup needs this path
// before the first connection is opened (Configuration lives there), but loading the .img tree can
// wait. init() sets it again and does the actual load.
void set_root(GLFMDisplay *pApp);

// The directory init was given, which is the only place this app may write a file of its own. Empty
// until init (or set_root) has run, so anything that needs it reads it when it writes rather than
// once at startup.
const std::string &root_path();
}  // namespace ms::ImgFiles
