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

#include <string>

#include "Template/Singleton.h"
#include "Template/TypeMap.h"
#include "Util/StringHandling.h"

namespace ms {
// Manages the 'Settings' file which contains configurations set by user
// behavior
class Configuration : public Singleton<Configuration> {
public:
    // Add the settings which will be used and load them
    Configuration();

    // Save.
    ~Configuration() override;

    // Load all settings
    // If something is missing, set the default value.
    // Can be used for reloading
    void load();

    // Save the current settings.
    void save() const;

    // Get private member SHOW_FPS
    bool get_show_fps() const;

    // Get private member SHOW_PACKETS
    bool get_show_packets() const;

    // Get private member AUTO_LOGIN
    bool get_auto_login() const;

    // Get the world to login with
    uint8_t get_auto_world();

    // Get the channel to login with
    uint8_t get_auto_channel();

    // Get the account to login with
    std::string get_auto_acc();

    // Get the password to login with
    std::string get_auto_pass();

    // Get the pic to login with
    std::string get_auto_pic();

    // Get the character id to login with
    int32_t get_auto_cid();

    // Get private member TITLE
    std::string get_title() const;

    // Get private member VERSION
    std::string get_version() const;

    // Get private member JOINLINK
    std::string get_joinlink() const;

    // Get private member WEBSITE
    std::string get_website() const;

    // Get private member FINDID
    std::string get_findid() const;

    // Get private member FINDPASS
    std::string get_findpass() const;

    // Get private member CHARGENX
    std::string get_chargenx() const;

    // Set private member MACS
    void set_macs(std::string macs);

    // Set private member HWID
    void set_hwid(const std::string &hwid, std::string volumeSerialNumber);

    // Get private member MACS
    std::string get_macs();

    // Get private member HWID
    std::string get_hwid();

    // Get the Hard Drive Volume Serial Number
    std::string get_vol_serial_num();

    // Whether to show the weekly maple star in Maple Chat
    bool get_show_weekly();

    // Set whether to show the weekly maple star in Maple Chat
    void set_show_weekly(bool value);

    // Get the character's selected world
    uint8_t get_worldid();

    // Set the character's selected world
    void set_worldid(uint8_t id);

    // Get the character's selected channel
    uint8_t get_channelid();

    // Set the character's selected channel
    void set_channelid(uint8_t id);
    // Check if the current account is an admin account
    bool get_admin();
    // Check whether the current account is an admin account
    void set_admin(bool value);

    // The account this run is signed in as, as the server named it back. Not the id written down for
    // the next start: that one is only kept when the reader asked to be remembered, and what is
    // remembered about a character has to follow whoever actually logged in.
    const std::string &get_account();

    // Set private member account_name
    void set_account(std::string name);

    // Base class for an entry in the settings file
    class Entry {
    protected:
        Entry(const char *n, const char *v) : name(n), value(v), default_value(v) {}

        std::string name;
        std::string value;
        std::string default_value;

    private:
        friend class Configuration;

        std::string to_string() const { return name + " = " + value; }
    };

    // Setting which converts to a boolean
    class BoolEntry : public Entry {
    public:
        void save(bool b);

        bool load() const;

    protected:
        using Entry::Entry;
    };

    // Setting which uses the raw string
    class StringEntry : public Entry {
    public:
        void save(std::string str);

        std::string load() const;

    protected:
        using Entry::Entry;
    };

    // Setting which converts to a Point<int16_t>
    class PointEntry : public Entry {
    public:
        void save(Point<int16_t> p);

        Point<int16_t> load() const;

        // Whether the position is still the built-in default, i.e. the window has never been
        // dragged away from it.
        bool is_default() const {
            return value == default_value;
        }

    protected:
        using Entry::Entry;
    };

    // Setting which converts to an integer type.
    template<class T>
    class IntegerEntry : public Entry {
    public:
        void save(T num) { value = std::to_string(num); }

        T load() const { return string_conversion::or_zero<T>(value); }

    protected:
        using Entry::Entry;
    };

    // Setting which converts to a byte
    class ByteEntry : public IntegerEntry<uint8_t> {
    protected:
        using IntegerEntry::IntegerEntry;
    };

    // Setting which converts to a short
    class ShortEntry : public IntegerEntry<uint16_t> {
    protected:
        using IntegerEntry::IntegerEntry;
    };

    // Setting which converts to an int
    class IntEntry : public IntegerEntry<uint32_t> {
    protected:
        using IntegerEntry::IntegerEntry;
    };

    // Setting which converts to a long
    class LongEntry : public IntegerEntry<uint64_t> {
    protected:
        using IntegerEntry::IntegerEntry;
    };

private:
    template<typename T>
    friend struct Setting;

    // The settings file, found in the directory this app is allowed to write. Resolved whenever the
    // file is opened, because that directory is not known yet when the first setting is read.
    std::string file_name() const;

    const char *SETTINGS_NAME = "Settings";
    const char *TITLE = "msclient";
    const char *VERSION = "0.4.0";
    const char *JOINLINK = "https://www.nexon.com/account/en/create";
    const char *WEBSITE = "http://maplestory.nexon.net/";
    const char *FINDID = "https://www.nexon.com/account/en/login";
    const char *FINDPASS = "https://www.nexon.com/account/en/reset-password";
    const char *CHARGENX = "https://billing.nexon.net/PurchaseNX";
    const bool SHOW_FPS = true;
    const bool SHOW_PACKETS = true;
    const bool AUTO_LOGIN = false;
    const uint8_t auto_world = 0;
    const uint8_t auto_channel = 0;
    const std::string auto_acc = "";
    const std::string auto_pass = "";
    const std::string auto_pic = "";
    const int32_t auto_cid = 0;
    bool show_weekly = true;
    std::string MACS;
    std::string HWID;
    std::string VolumeSerialNumber;
    uint8_t worldid;
    uint8_t channelid;
    bool admin;
    std::string account_name;
    TypeMap<Entry> settings;
};

// Legacy fallback entry. On Android the address actually dialled comes from hostip.txt, which accepts
// IPv4 literals, IPv6 literals (bare or in brackets), hostnames, and an optional ":port" suffix.
struct ServerIP : public Configuration::StringEntry {
    ServerIP() : StringEntry("ServerIP", "127.0.0.1") {}
};

// Port which the client will connect to when hostip.txt does not specify one.
struct ServerPort : public Configuration::StringEntry {
    ServerPort() : StringEntry("ServerPort", "8484") {}
};

// Whether to start in full screen mode
struct Fullscreen : public Configuration::BoolEntry {
    Fullscreen() : BoolEntry("Fullscreen", "false") {}
};

// The width of the screen
struct Width : public Configuration::ShortEntry {
    Width() : ShortEntry("Width", "1280") {}
};

// The height of the screen
struct Height : public Configuration::ShortEntry {
    Height() : ShortEntry("Height", "720") {}
};

// Whether to use VSync
struct VSync : public Configuration::BoolEntry {
    VSync() : BoolEntry("VSync", "true") {}
};

// The normal font which will be used
struct FontPathNormal : public Configuration::StringEntry {
    FontPathNormal() :
        StringEntry("FontPathNormal", "Roboto-Regular.ttf") {}
};

// The bold font which will be used
struct FontPathBold : public Configuration::StringEntry {
    FontPathBold() :
        StringEntry("FontPathBold", "Roboto-Bold.ttf") {}
};

// Music Volume
// Number from 0 to 100
struct BGMVolume : public Configuration::ByteEntry {
    BGMVolume() : ByteEntry("BGMVolume", "50") {}
};

// Sound Volume
// Number from 0 to 100
struct SFXVolume : public Configuration::ByteEntry {
    SFXVolume() : ByteEntry("SFXVolume", "50") {}
};

// Whether to save the last used account name
// Remembering the id is the behavior a phone player expects from the start, so this begins on; the
// checkbox on the login screen is what turns it back off.
struct SaveLogin : public Configuration::BoolEntry {
    SaveLogin() : BoolEntry("SaveLogin", "true") {}
};

// The last used account name
struct DefaultAccount : public Configuration::StringEntry {
    DefaultAccount() : StringEntry("Account", "") {}
};

// The last used world
struct DefaultWorld : public Configuration::ByteEntry {
    DefaultWorld() : ByteEntry("World", "0") {}
};

// The last used channel
struct DefaultChannel : public Configuration::ByteEntry {
    DefaultChannel() : ByteEntry("Channel", "0") {}
};

// The character each account last chose, as "account=characterid" pairs: "admin=100001;toddd=100044".
// The character's own id and not the box it was sitting in, because the boxes are one world's list
// and move about when a character is created or deleted.
struct LastCharacters : public Configuration::StringEntry {
    LastCharacters() : StringEntry("LastCharacters", "") {}
};

// The default position of UIStatsInfo
struct PosSTATS : public Configuration::PointEntry {
    PosSTATS() : PointEntry("PosSTATS", "(72,72)") {}
};

// The default position of UIEquipInventory
struct PosEQINV : public Configuration::PointEntry {
    PosEQINV() : PointEntry("PosEQINV", "(250,160)") {}
};

// The default position of UIItemInventory
struct PosINV : public Configuration::PointEntry {
    PosINV() : PointEntry("PosINV", "(300,160)") {}
};

// The default position of UISkillBook
struct PosSKILL : public Configuration::PointEntry {
    PosSKILL() : PointEntry("PosSKILL", "(96,96)") {}
};

// The default position of UIQuestLog
struct PosQUEST : public Configuration::PointEntry {
    PosQUEST() : PointEntry("PosQUEST", "(300,160)") {}
};

// The default position of UIWorldMap
struct PosMAP : public Configuration::PointEntry {
    PosMAP() : PointEntry("PosMAP", "(100,35)") {}
};

// The default position of UIUserList
struct PosUSERLIST : public Configuration::PointEntry {
    PosUSERLIST() : PointEntry("PosUSERLIST", "(104, 104)") {}
};



// The default position of UIMiniMap
struct PosMINIMAP : public Configuration::PointEntry {
    PosMINIMAP() : PointEntry("PosMINIMAP", "(0, 0)") {}
};

// The default position of UIPartyHP
struct PosPARTYHP : public Configuration::PointEntry {
    PosPARTYHP() : PointEntry("PosPARTYHP", "(15, 260)") {}
};

// The default position of UIShop
struct PosSHOP : public Configuration::PointEntry {
    PosSHOP() : PointEntry("PosSHOP", "(146, 48)") {}
};

// The default position of UINotice
struct PosNOTICE : public Configuration::PointEntry {
    PosNOTICE() : PointEntry("PosNOTICE", "(400, 285)") {}
};

// The default position of UIChat and UIRank
struct PosMAPLECHAT : public Configuration::PointEntry {
    PosMAPLECHAT() : PointEntry("PosMAPLECHAT", "(50, 46)") {}
};

// The default position of UIChannel
struct PosCHANNEL : public Configuration::PointEntry {
    PosCHANNEL() : PointEntry("PosCHANNEL", "(215, 100)") {}
};

// The default position of UIJoypad
struct PosJOYPAD : public Configuration::PointEntry {
    PosJOYPAD() : PointEntry("PosJOYPAD", "(312, 134)") {}
};

// The default position of UIEvent
struct PosEVENT : public Configuration::PointEntry {
    PosEVENT() : PointEntry("PosEVENT", "(99, 100)") {}
};

// The default position of UIKeyConfig
struct PosKEYCONFIG : public Configuration::PointEntry {
    PosKEYCONFIG() : PointEntry("PosKEYCONFIG", "(65, 50)") {}
};

// The default position of UIGamepadConfig
struct PosGAMEPADCONFIG : public Configuration::PointEntry {
    PosGAMEPADCONFIG() : PointEntry("PosGAMEPADCONFIG", "(65, 50)") {}
};

// The default position of UISystemButton
struct PosSYSTEMBUTTON : public Configuration::PointEntry {
    PosSYSTEMBUTTON() : PointEntry("PosSYSTEMBUTTON", "(65, 50)") {}
};

// Controller bindings, as the slots whose binding isn't the default one:
// "slot=type,action;slot=type,action". Empty means every slot does what it does out of the box.
struct GamepadBindings : public Configuration::StringEntry {
    GamepadBindings() : StringEntry("GamepadBindings", "") {}
};

// On-screen gamepad layout offsets from the default places, as "control=dx,dy;control=dx,dy".
// Control indices follow the button order, with the movement stick last. Empty means defaults.
// This is what the device uses before a character is known; each character's own layout lives in
// VirtualGamepadLayouts.
struct VirtualGamepadLayout : public Configuration::StringEntry {
    VirtualGamepadLayout() : StringEntry("VirtualGamepadLayout", "") {}
};

// On-screen gamepad control visibility and opacity: "control=hidden,percent;..." where hidden is
// 1 or 0 and percent runs from 20 to 100. Empty means every control shown at full opacity.
// The device-wide line before a character is known; per-character styles are in VirtualGamepadStyles.
struct VirtualGamepadStyle : public Configuration::StringEntry {
    VirtualGamepadStyle() : StringEntry("VirtualGamepadStyle", "") {}
};

// Per-character gamepad layouts, as "characterid:control=dx,dy;...|characterid:...". Written by the
// build before the layout moved to the server; read once and uploaded, then removed.
struct VirtualGamepadLayouts : public Configuration::StringEntry {
    VirtualGamepadLayouts() : StringEntry("VirtualGamepadLayouts", "") {}
};

// Per-character gamepad styles, same "characterid:..." packing as VirtualGamepadLayouts.
struct VirtualGamepadStyles : public Configuration::StringEntry {
    VirtualGamepadStyles() : StringEntry("VirtualGamepadStyles", "") {}
};

// The default position of UIOptionMenu
struct PosOPTIONMENU : public Configuration::PointEntry {
    PosOPTIONMENU() : PointEntry("PosUSERLIST", "(170, -1)") {}
};

// The default position of UICharInfo
struct PosCHARINFO : public Configuration::PointEntry {
    PosCHARINFO() : PointEntry("PosCHARINFO", "(264, 264)") {}
};

// Whether to use a simple version of UIMiniMap
struct MiniMapSimpleMode : public Configuration::BoolEntry {
    MiniMapSimpleMode() : BoolEntry("MiniMapSimpleMode", "false") {}
};

// Whether to use default helpers for UIMiniMap
struct MiniMapDefaultHelpers : public Configuration::BoolEntry {
    MiniMapDefaultHelpers() : BoolEntry("MiniMapDefaultHelpers", "false") {}
};

template<typename T>
// Can be used to access settings.
struct Setting {
    // Access a setting.
    static T &get() {
        static_assert(std::is_base_of<Configuration::Entry, T>::value,
                      "template parameter T for Setting must inherit from "
                      "Configuration::Entry.");

        auto *entry = Configuration::get().settings.get<T>();

        if (entry) {
            return *entry;
        }
        static T defaultentry;
        return defaultentry;
    }
};
}  // namespace ms