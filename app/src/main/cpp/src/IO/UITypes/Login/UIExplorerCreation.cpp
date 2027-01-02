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
#include "UIExplorerCreation.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <imgwz/wz.hpp>

#include "../../Audio/Audio.h"
#include "../../Configuration.h"
#include "../../Data/ItemData.h"
#include "../../Graphics/PanelRenderer.h"
#include "../../Net/Packets/CharCreationPackets.h"
#include "../../UIStrings.h"
#include "../Components/MapleButton.h"
#include "../UI.h"
#include "UICharSelect.h"
#include "UILoginNotice.h"

namespace ms {
namespace {
auto fn_create_char = []<typename... T>(T && ...args) {
    CreateCharPacket(std::forward<T>(args)...).dispatch();
};

// Where the board sits in the interface's own coordinates: its box is x 486..711, y 95..472, so this
// is the point it is grown about. Growing about the board's own centre keeps it over the part of the
// picture it has always covered instead of drifting into a corner of the screen.
constexpr Point<int16_t> BOARD_CENTRE(598, 283);

// Growing about the centre alone lifts the board by 67, and the frame's clear window - which is
// x 37..761, y 39..548 of the interface - only lets a board that starts at y 95 be lifted by 56
// before its top edge crosses the border. The frame stays on the interface, which the panel now
// composites over, so a board that crossed it would cover the border instead of hiding under it;
// either way it has to stay inside.
constexpr int16_t BOARD_LIFT = 59;

// The translation from the interface's coordinates into the panel's for everything on the board.
Point<int16_t> board_shift() {
    Point<int16_t> centred =
        Constants::to_panel_space(BOARD_CENTRE) - BOARD_CENTRE;

    return Point<int16_t>(centred.x(), -BOARD_LIFT);
}

// What colours a hair style can be dyed is whichever ids its art carries: a style is the id with the
// last digit zeroed and each colour is one more, so one walk over the art files gives every style its
// palette. The server's tables decide which styles may be created; the colour is only a rendering
// question, so it comes off the client's own files rather than a third table.
const std::vector<uint8_t> &hair_palette(int32_t style) {
    static std::map<int32_t, std::vector<uint8_t>> palettes = [] {
        std::map<int32_t, std::vector<uint8_t>> found;

        for (const img::node &file : img::wz::character["Hair"]) {
            int32_t id = 0;

            for (char digit : file.name()) {
                if (digit < '0' || digit > '9') {
                    break;
                }

                id = id * 10 + (digit - '0');
            }

            if (id != 0) {
                found[id - id % 10].push_back(id % 10);
            }
        }

        return found;
    }();
    // A colour-template style stores only its base image; the colour ids are listed under the
    // `_palette` node of that image. Merge them the first time such a style is asked for.
    static std::map<int32_t, bool> resolved;

    static const std::vector<uint8_t> empty;

    auto palette = palettes.find(style);

    if (palette == palettes.end()) {
        return empty;
    }

    if (palette->second.size() == 1 && palette->second[0] == 0
        && !resolved[style]) {
        resolved[style] = true;
        img::node base =
            img::wz::character["Hair"]["000" + std::to_string(style) + ".img"];
        img::node encoded = base["_palette"];
        auto &colors = palette->second;

        for (const img::node &entry : encoded) {
            std::string name = entry.name();

            if (name.size() == 1 && name[0] >= '0' && name[0] <= '9') {
                colors.push_back(static_cast<uint8_t>(name[0] - '0'));
            }
        }

        std::sort(colors.begin(), colors.end());
        colors.erase(std::unique(colors.begin(), colors.end()), colors.end());
    }

    return palette->second;
}

int32_t face_style_of(int32_t id) {
    return id - ((id / 100) % 10) * 100;
}

uint8_t face_color_of(int32_t id) {
    return static_cast<uint8_t>((id / 100) % 10);
}

const char *face_color_name(uint8_t color) {
    constexpr size_t count = sizeof(UIStrings::Creation::FACE_COLORS)
                             / sizeof(UIStrings::Creation::FACE_COLORS[0]);

    return color < count
               ? UIStrings::text(UIStrings::Creation::FACE_COLORS[color])
               : "";
}

constexpr size_t ROW_FACE = 0;
constexpr size_t ROW_EYE = 1;
constexpr size_t ROW_HAIR = 2;
constexpr size_t ROW_HAIRCOLOR = 3;
constexpr size_t ROW_SKIN = 4;
constexpr size_t ROW_EAR = 5;
constexpr size_t ROW_TOP = 6;
constexpr size_t ROW_BOT = 7;
constexpr size_t ROW_SHOES = 8;
constexpr size_t ROW_WEAPON = 9;
constexpr size_t ROW_COUNT = 10;
constexpr size_t EAR_COUNT = 4;
constexpr uint16_t BUTTON_PRESS_MS = 120;

// The style picker that opens on the left of the board when its face or hair name is tapped. The
// parchment is CustomizeChar/000/scroll/0 (242 wide); it is squeezed to 218 wide so it fits
// between the frame's left border and the character preview, which it would otherwise cover.
// The parchment interior then runs roughly x 13..209, y 18..205.
constexpr Point<int16_t> STYLE_POPUP_POS(170, 176);
constexpr int16_t STYLE_POPUP_WIDTH = 218;
constexpr int16_t STYLE_POPUP_HEIGHT = 214;
constexpr int16_t STYLE_COLUMNS = 3;
constexpr int16_t STYLE_VISIBLE_ROWS = 3;
constexpr Point<int16_t> STYLE_GRID_ORIGIN(17, 24);
constexpr Point<int16_t> STYLE_CELL_PITCH(60, 58);
constexpr uint16_t STYLE_CONTENT_FADE_MS = 150;
// Anchor of the head preview inside a cell. Stand1 frame 0 puts the blank head canvas at
// (-23,-64)..(+16,-29) around the body anchor unflipped (and mirrored for a right-facing look),
// so this offset lands its centre on the cell's centre. Hair styles are drawn smaller so long
// styles stay inside their cell instead of running over the row below.
constexpr Point<int16_t> STYLE_FACE_PREVIEW_ANCHOR(26, 76);
constexpr Point<int16_t> STYLE_HAIR_PREVIEW_ANCHOR(27, 66);
constexpr float STYLE_HAIR_PREVIEW_SCALE = 0.8f;
// The popup draws its own scrollbar instead of Slider: a long style list has more rows than the
// strip has pixels, which made Slider's integer row height collapse to zero and hid its thumb.
constexpr int16_t STYLE_SCROLL_X = 197;
constexpr int16_t STYLE_SCROLL_TOP = 24;
constexpr int16_t STYLE_SCROLL_BOTTOM = 184;
constexpr int16_t STYLE_SCROLL_BUTTON_H = 12;
constexpr int16_t STYLE_SCROLL_THUMB_H = 26;
constexpr int16_t STYLE_SCROLL_THUMB_MIN_Y =
    STYLE_SCROLL_TOP + STYLE_SCROLL_BUTTON_H;
constexpr int16_t STYLE_SCROLL_THUMB_MAX_Y = 158;
constexpr int16_t STYLE_SCROLL_ART_WIDTH = 242;
// The face and hair rows are pitched 18 apart; the names sit between the step arrows.
constexpr int16_t STYLE_NAME_LEFT = 569;
constexpr int16_t STYLE_NAME_RIGHT = 682;
constexpr int16_t STYLE_NAME_TOP = 192;
constexpr int16_t STYLE_NAME_HEIGHT = 18;
// The page counter sits just below the scroll's bottom-right corner, outside the artwork.
constexpr int16_t STYLE_PAGE_LABEL_TOP = STYLE_POPUP_HEIGHT + 2;
}  // namespace

auto fn_name_char = [](auto name) { NameCharPacket(name).dispatch(); };

BoolPair<std::vector<int32_t>> UIExplorerCreation::available_faces_;
BoolPair<std::vector<int32_t>> UIExplorerCreation::available_hairs_;

void UIExplorerCreation::set_available_styles(
    BoolPair<std::vector<int32_t>> faces,
    BoolPair<std::vector<int32_t>> hairs) {
    available_faces_ = std::move(faces);
    available_hairs_ = std::move(hairs);
}

UIExplorerCreation::UIExplorerCreation() :
    UIElement(board_shift(), Point<int16_t>(800, 600)) {
    gender_ = false;
    charset_ = false;
    named_ = false;
    haircolor_ = 0;
    facecolor_ = 0;

    std::string version_text = Configuration::get().get_version();
    version_ = Text(Text::Font::A11M,
                    Text::Alignment::LEFT,
                    Color::Name::LEMONGRASS,
                    UIStrings::Version::PREFIX + version_text);
    style_page_label_ = StrokeOutlinedText(Text::Font::A13B,
                                           Text::Font::A13B_OUTLINE,
                                           Text::Alignment::RIGHT,
                                           Color::Name::ORANGERED,
                                           Color::Name::WHITE);

    img::node Login = img::wz::ui["Login.img"];
    img::node Common = Login["Common"];
    img::node CustomizeChar = Login["CustomizeChar"]["000"];
    img::node back = img::wz::map001["Back"]["login.img"]["back"];
    img::node board = CustomizeChar["board"];
    img::node genderSelect = CustomizeChar["genderSelect"];

    sky_ = back["2"];
    cloud_ = back["27"];

    scenery_ = Sprite(back["14"], Point<int16_t>(250, 302));

    sprites_gender_select_.emplace_back(board["genderTop"],
                                        Point<int16_t>(487, 95));
    sprites_gender_select_.emplace_back(board["boardMid"],
                                        Point<int16_t>(487, 209));
    sprites_gender_select_.emplace_back(board["boardBottom"],
                                        Point<int16_t>(486, 329));
    sprites_lookboard_.emplace_back(CustomizeChar["charSet"],
                                    Point<int16_t>(486, 95));

    // Rows: FACE, EYE COLOR, HAIR STYLE, hair-colour chips (no bar), SKIN, EARS, OUTFIT,
    // BOTTOM, SHOES, WEAPON. Every bar is the same blank sprite; the titles are drawn as text.
    img::node avatarSel = CustomizeChar["avatarSel"];
    img::node blankbar = avatarSel["6"]["normal"];
    constexpr size_t BAR_ROWS[] = {
        ROW_FACE, ROW_EYE, ROW_HAIR, ROW_SKIN, ROW_EAR, ROW_TOP, ROW_BOT, ROW_SHOES, ROW_WEAPON};
    for (size_t row : BAR_ROWS) {
        sprites_lookboard_.emplace_back(blankbar,
                                        Point<int16_t>(497, 197 + (row * 18)));
    }

    buttons_[Buttons::BT_CHARC_GENDER_M] =
        std::make_unique<MapleButton>(genderSelect["male"],
                                      Point<int16_t>(487, 109));
    buttons_[Buttons::BT_CHARC_GEMDER_F] =
        std::make_unique<MapleButton>(genderSelect["female"],
                                      Point<int16_t>(485, 109));
    buttons_[Buttons::BT_CHARC_FACEL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_FACE * 18)));
    buttons_[Buttons::BT_CHARC_FACER] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_FACE * 18)));
    buttons_[Buttons::BT_CHARC_HAIRL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_HAIR * 18)));
    buttons_[Buttons::BT_CHARC_HAIRR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_HAIR * 18)));
    buttons_[Buttons::BT_CHARC_SKINL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_SKIN * 18)));
    buttons_[Buttons::BT_CHARC_SKINR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_SKIN * 18)));
    buttons_[Buttons::BT_CHARC_EARL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_EAR * 18)));
    buttons_[Buttons::BT_CHARC_EARR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_EAR * 18)));
    buttons_[Buttons::BT_CHARC_TOPL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_TOP * 18)));
    buttons_[Buttons::BT_CHARC_TOPR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_TOP * 18)));
    buttons_[Buttons::BT_CHARC_BOTL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_BOT * 18)));
    buttons_[Buttons::BT_CHARC_BOTR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_BOT * 18)));
    buttons_[Buttons::BT_CHARC_SHOESL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_SHOES * 18)));
    buttons_[Buttons::BT_CHARC_SHOESR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_SHOES * 18)));
    buttons_[Buttons::BT_CHARC_WEPL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_WEAPON * 18)));
    buttons_[Buttons::BT_CHARC_WEPR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_WEAPON * 18)));
    buttons_[Buttons::BT_CHARC_EYECOLORL] =
        std::make_unique<MapleButton>(CustomizeChar["BtLeft"],
                                      Point<int16_t>(552, 198 + (ROW_EYE * 18)));
    buttons_[Buttons::BT_CHARC_EYECOLORR] =
        std::make_unique<MapleButton>(CustomizeChar["BtRight"],
                                      Point<int16_t>(684, 198 + (ROW_EYE * 18)));

    for (size_t i = 0; i <= 7; i++) {
        buttons_[Buttons::BT_CHARC_HAIRC0 + i] =
            std::make_unique<MapleButton>(CustomizeChar["hairSelect"][i],
                                          Point<int16_t>(549 + (i * 15),
                                                         198 + (ROW_HAIRCOLOR * 18)));
        buttons_[Buttons::BT_CHARC_HAIRC0 + i]->set_active(false);
    }

    buttons_[Buttons::BT_CHARC_FACEL]->set_active(false);
    buttons_[Buttons::BT_CHARC_FACER]->set_active(false);
    buttons_[Buttons::BT_CHARC_HAIRL]->set_active(false);
    buttons_[Buttons::BT_CHARC_HAIRR]->set_active(false);
    buttons_[Buttons::BT_CHARC_SKINL]->set_active(false);
    buttons_[Buttons::BT_CHARC_SKINR]->set_active(false);
    buttons_[Buttons::BT_CHARC_EARL]->set_active(false);
    buttons_[Buttons::BT_CHARC_EARR]->set_active(false);
    buttons_[Buttons::BT_CHARC_TOPL]->set_active(false);
    buttons_[Buttons::BT_CHARC_TOPR]->set_active(false);
    buttons_[Buttons::BT_CHARC_BOTL]->set_active(false);
    buttons_[Buttons::BT_CHARC_BOTR]->set_active(false);
    buttons_[Buttons::BT_CHARC_SHOESL]->set_active(false);
    buttons_[Buttons::BT_CHARC_SHOESR]->set_active(false);
    buttons_[Buttons::BT_CHARC_WEPL]->set_active(false);
    buttons_[Buttons::BT_CHARC_WEPR]->set_active(false);
    buttons_[Buttons::BT_CHARC_EYECOLORL]->set_active(false);
    buttons_[Buttons::BT_CHARC_EYECOLORR]->set_active(false);

    buttons_[Buttons::BT_CHARC_OK] =
        std::make_unique<MapleButton>(CustomizeChar["BtYes"],
                                      Point<int16_t>(514, 394));
    buttons_[Buttons::BT_CHARC_CANCEL] =
        std::make_unique<MapleButton>(CustomizeChar["BtNo"],
                                      Point<int16_t>(590, 394));

    nameboard_ = CustomizeChar["charName"];
    namechar_ = Textfield(
        Text::Font::A13M,
        Text::Alignment::LEFT,
        Color::Name::WHITE,
        Rectangle<int16_t>(Point<int16_t>(522, 198), Point<int16_t>(630, 256)),
        12);
    // The server's name field is 20 UTF-8 bytes: six CJK characters fill 18 of them.
    namechar_.set_byte_limit(20);

    // The board is composited on the panel, so the field is hit-tested in the panel's units.
    namechar_.set_panel_space(true);

    sprites_pinned_.emplace_back(Common["frame"], Point<int16_t>(400, 300));
    sprites_pinned_.emplace_back(Common["step"]["3"], Point<int16_t>(40, 0));

    // The arrow is pinned to the corner of the screen, not to the board, so it stays on the
    // interface at the size every other login screen draws it and is not in the panel's button list.
    back_button_ = std::make_unique<MapleButton>(Login["Common"]["BtStart"],
                                                 Point<int16_t>(0, 515));

    namechar_.set_state(Textfield::DISABLED);

    namechar_.set_enter_callback(
        [&](const std::string &) { button_pressed(Buttons::BT_CHARC_OK); });

    namechar_.set_key_callback(KeyAction::Id::ESCAPE, [&]() {
        button_pressed(Buttons::BT_CHARC_CANCEL);
    });

    facename_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);
    eyecolorname_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);
    static_assert(sizeof(UIStrings::Creation::ROW_TITLES)
                      / sizeof(UIStrings::Creation::ROW_TITLES[0])
                  == ROW_COUNT);
    for (size_t r = 0; r < rowlabels_.size(); r++) {
        rowlabels_[r] = Text(Text::Font::A9M,
                             Text::Alignment::CENTER,
                             Color::Name::OPTIONLABEL,
                             UIStrings::text(UIStrings::Creation::ROW_TITLES[r]));
    }
    hairname_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);
    bodyname_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);
    earpair_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER,
             Color::Name::LIGHTGREY);
    topname_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);
    botname_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);
    shoename_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);
    wepname_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::BLACK);

    // The faces come from the server as colour-resolved ids; the page turns them back into
    // styles plus palettes so the face arrows step shapes and the eye row steps colours.
    for (bool f : {false, true}) {
        auto &palettes = face_palettes_[f ? 1 : 0];

        for (int32_t id : available_faces_[f]) {
            int32_t style = face_style_of(id);
            uint8_t color = face_color_of(id);
            auto &palette = palettes[style];

            if (std::find(palette.begin(), palette.end(), color)
                == palette.end()) {
                palette.push_back(color);
            }
        }

        for (auto &entry : palettes) {
            std::sort(entry.second.begin(), entry.second.end());
            face_styles_[f].push_back(entry.first);
        }
    }

    // The faces and hairs come from the server: which styles may be created is its decision, held in
    // two tables and sent with the character list. MakeCharInfo.img no longer has any say here.
    hairs_[false] = available_hairs_[false];
    hairs_[true] = available_hairs_[true];

    // Skin and clothes are still the Adventurer set; Premium was the Noblesse set and Orient the
    // Legend set, and every look they offered is selectable here too.
    img::node mkinfo = img::wz::etc["MakeCharInfo.img"];

    for (size_t i = 0; i < 2; i++) {
        bool f = (i == 0);
        std::string gender = f ? "Female" : "Male";

        std::vector<img::node> charsets = {
            mkinfo["Info"]["Char" + gender],
            mkinfo["PremiumChar" + gender],
            mkinfo["OrientChar" + gender]};

        auto add_unique = [](auto &ids, auto value) {
            if (std::find(ids.begin(), ids.end(), value) == ids.end()) {
                ids.push_back(value);
            }
        };

        for (const auto &CharGender : charsets) {
            for (const auto &node : CharGender) {
                int num = stoi(node.name());

                if (num < 3) {
                    continue;
                }

                for (const auto &idnode : node) {
                    int32_t value = idnode;

                    switch (num) {
                        case 3:
                            add_unique(skins_[f], static_cast<uint8_t>(value));
                            break;
                        case 4: add_unique(tops_[f], value); break;
                        case 5: add_unique(bots_[f], value); break;
                        case 6: add_unique(shoes_[f], value); break;
                        case 7: add_unique(weapons_[f], value); break;
                    }
                }
            }
        }
    }

    female_ = false;
    randomize_look();

    newchar_.set_direction(true);

    cloudfx_ = 200.0f;

    img::node scroll = CustomizeChar["scroll"]["0"];

    for (size_t i = 0; i < style_scroll_frames_.size(); i++) {
        style_scroll_frames_[i] = scroll[i];
    }

    for (size_t i = 0; i < style_scroll_delays_.size(); i++) {
        int delay = scroll[i]["delay"];

        if (delay > 0) {
            style_scroll_delays_[i] = static_cast<uint16_t>(delay);
        }
    }

    img::node scroll_close = CustomizeChar["scroll"]["1"];

    for (size_t i = 0; i < style_scroll_close_frames_.size(); i++) {
        style_scroll_close_frames_[i] = scroll_close[i];

        int delay = scroll_close[i]["delay"];

        if (delay > 0) {
            style_scroll_close_delays_[i] = static_cast<uint16_t>(delay);
        }
    }

    // The archive's 1000ms on the rolled close frame is the closed-state hold; dismissing only
    // needs the bar to be seen rolling up before the popup goes away.
    style_scroll_close_delays_[3] = 80;

    img::node vscr = img::wz::ui["Basic.img"]["VScr9"];
    style_scroll_track_ = vscr["enabled"]["base"];
    style_scroll_thumb_ = vscr["enabled"]["thumb0"];
    style_scroll_prev_ = vscr["enabled"]["prev0"];
    style_scroll_next_ = vscr["enabled"]["next0"];
    style_white_ = img::wz::ui["UIWindow2.img"]["BitsSystem"]["equip"]["c"];
    style_shadow_ = img::wz::ui["Basic.img"]["iconShadow"]["0"];
    // The archive's shadow art carries a bottom-anchored offset; zero it so it can be placed by
    // its top-left corner under each preview head.
    style_shadow_.shift(Point<int16_t>(-4, -26));

    // Same anchor math BodyDrawInfo derives for stand1 frame 0: the body's neck minus the head's
    // neck plus the head's brow. Hair layers and the face are aligned against this point.
    img::node bodyframe = img::wz::character["00002000.img"]["stand1"]["0"];
    img::node headframe =
        img::wz::character["00012000.img"]["stand1"]["0"]["head"];
    Point<int16_t> body_neck = bodyframe["body"]["map"]["neck"];
    Point<int16_t> head_neck = headframe["map"]["neck"];
    Point<int16_t> head_brow = headframe["map"]["brow"];
    preview_face_pos_ = body_neck - head_neck + head_brow;
}

void UIExplorerCreation::draw(float inter) const {
    // The backdrop belongs to the interface; only the board goes onto the panel, which now
    // composites over the interface, so nothing here has to be shrunk on its way into that pass.
    for (size_t i = 0; i < 2; i++) {
        for (size_t k = 0; k < 800; k += sky_.width()) {
            sky_.draw(Point<int16_t>(k, (400 * i) - 100));
        }
    }

    int16_t cloudx = static_cast<int16_t>(cloudfx_) % 800;
    cloud_.draw(Point<int16_t>(cloudx - cloud_.width(), 310));
    cloud_.draw(Point<int16_t>(cloudx, 310));
    cloud_.draw(Point<int16_t>(cloudx + cloud_.width(), 310));

    scenery_.draw(Point<int16_t>(0, 0), inter);

    PanelRenderer::get().begin();

    if (!gender_) {
        for (size_t i = 0; i < sprites_gender_select_.size(); i++) {
            if (i == 1) {
                for (size_t f = 0; f <= 4; f++) {
                    sprites_gender_select_[i].draw(
                        position_ + Point<int16_t>(0, 24 * f),
                        inter);
                }
            } else {
                sprites_gender_select_[i].draw(position_, inter);
            }
        }

        UIElement::draw(inter);

        newchar_.draw(Constants::to_panel_space(Point<int16_t>(394, 339)),
                      inter);
    } else {
        if (!charset_) {
            for (const auto &sprite : sprites_lookboard_) {
                sprite.draw(position_, inter);
            }

            for (size_t row = 0; row < rowlabels_.size(); row++) {
                rowlabels_[row].draw(position_
                                     + Point<int16_t>(525, 196 + (row * 18)));
            }

            facename_.draw(position_ + Point<int16_t>(625, 193 + (ROW_FACE * 18)));
            eyecolorname_.draw(position_ + Point<int16_t>(625, 193 + (ROW_EYE * 18)));
            hairname_.draw(position_ + Point<int16_t>(625, 193 + (ROW_HAIR * 18)));
            bodyname_.draw(position_ + Point<int16_t>(625, 193 + (ROW_SKIN * 18)));
            earpair_.draw(position_ + Point<int16_t>(625, 193 + (ROW_EAR * 18)));
            topname_.draw(position_ + Point<int16_t>(625, 193 + (ROW_TOP * 18)));
            botname_.draw(position_ + Point<int16_t>(625, 193 + (ROW_BOT * 18)));
            shoename_.draw(position_ + Point<int16_t>(625, 193 + (ROW_SHOES * 18)));
            wepname_.draw(position_ + Point<int16_t>(625, 193 + (ROW_WEAPON * 18)));

            newchar_.draw(Constants::to_panel_space(Point<int16_t>(394, 339)),
                          inter);

            UIElement::draw_buttons(inter);

            if (style_popup_ != StylePopup::NONE) {
                draw_style_popup();
            }
        } else {
            if (!named_) {
                nameboard_.draw(position_ + Point<int16_t>(486, 95));

                namechar_.draw(position_);
                newchar_.draw(
                    Constants::to_panel_space(Point<int16_t>(394, 339)),
                    inter);

                UIElement::draw_buttons(inter);
            } else {
                nameboard_.draw(position_ + Point<int16_t>(486, 95));

                UIElement::draw_buttons(inter);

                for (const auto &sprite : sprites_keytype_) {
                    sprite.draw(position_, inter);
                }
            }
        }
    }

    PanelRenderer::get().end();

    // The frame and the step marker belong to the screen rather than to the board, as does the back
    // arrow. They stay on the interface, which the panel now composites over; the board is sized to
    // stay inside the frame's clear window, so nothing of theirs ends up covered.
    for (const Sprite &sprite : sprites_pinned_) {
        sprite.draw(Point<int16_t>(0, 0), inter);
    }

    back_button_->draw(Point<int16_t>(0, 0));

    version_.draw(Point<int16_t>(707, 1));
}

void UIExplorerCreation::update() {
    if (!gender_) {
        for (auto &sprite : sprites_gender_select_) {
            sprite.update();
        }

        newchar_.update(Constants::TIMESTEP);
    } else {
        if (!charset_) {
            for (auto &sprite : sprites_lookboard_) {
                sprite.update();
            }

            newchar_.update(Constants::TIMESTEP);
        } else {
            if (!named_) {
                namechar_.update(position_);
                newchar_.update(Constants::TIMESTEP);
            } else {
                for (auto &sprite : sprites_keytype_) {
                    sprite.update();
                }

                namechar_.set_state(Textfield::State::DISABLED);
            }
        }
    }

    UIElement::update();

    // The backdrop and the furniture are no longer in the base class's list, because they are drawn
    // on the interface while everything that used to be next to them goes onto the panel.
    scenery_.update();

    for (auto &sprite : sprites_pinned_) {
        sprite.update();
    }

    back_button_->update();

    if (pending_button_ != NO_PENDING_BUTTON_) {
        if (press_ms_ <= Constants::TIMESTEP) {
            const uint16_t buttonid = pending_button_;
            pending_button_ = NO_PENDING_BUTTON_;
            press_ms_ = 0;
            restore_button_states();
            run_button_action(buttonid);
        } else {
            press_ms_ -= Constants::TIMESTEP;
        }
    }

    cloudfx_ += 0.25f;

    if (style_popup_ != StylePopup::NONE) {
        switch (style_popup_phase_) {
            case StylePopupPhase::OPENING:
                if (style_scroll_frame_ms_ <= Constants::TIMESTEP) {
                    ++style_scroll_frame_;

                    if (style_scroll_frame_ < 2) {
                        style_scroll_frame_ms_ =
                            style_scroll_delays_[style_scroll_frame_];
                    } else {
                        style_popup_phase_ = StylePopupPhase::OPEN;
                        style_popup_content_ = 0.0f;
                    }
                } else {
                    style_scroll_frame_ms_ -= Constants::TIMESTEP;
                }
                break;
            case StylePopupPhase::OPEN:
                if (style_popup_content_ < 1.0f) {
                    style_popup_content_ = std::min(
                        1.0f,
                        style_popup_content_
                            + static_cast<float>(Constants::TIMESTEP)
                                  / static_cast<float>(STYLE_CONTENT_FADE_MS));
                }
                break;
            case StylePopupPhase::CLOSING_FADE:
                if (style_popup_content_ > 0.0f) {
                    style_popup_content_ = std::max(
                        0.0f,
                        style_popup_content_
                            - static_cast<float>(Constants::TIMESTEP)
                                  / static_cast<float>(STYLE_CONTENT_FADE_MS));
                } else {
                    style_popup_phase_ = StylePopupPhase::CLOSING_ROLL;
                    style_scroll_frame_ = 0;
                    style_scroll_frame_ms_ = style_scroll_close_delays_[0];
                }
                break;
            case StylePopupPhase::CLOSING_ROLL:
                if (style_scroll_frame_ms_ <= Constants::TIMESTEP) {
                    ++style_scroll_frame_;

                    if (style_scroll_frame_
                        < static_cast<int8_t>(style_scroll_close_frames_.size())) {
                        style_scroll_frame_ms_ =
                            style_scroll_close_delays_[style_scroll_frame_];
                    } else {
                        close_style_popup();
                    }
                } else {
                    style_scroll_frame_ms_ -= Constants::TIMESTEP;
                }
                break;
        }
    }
}

Cursor::State UIExplorerCreation::send_cursor(bool clicked,
                                              Point<int16_t> cursorpos) {
    // The back arrow is on the interface rather than on the panel, so it is asked what it covers in
    // the units the pointer arrives in, before those units are converted for everything on the board.
    // The padding matches UIElement::button_at, since this button is outside the loop that applies it.
    constexpr int16_t TOUCH_PAD = 6;
    Rectangle<int16_t> backbounds =
        back_button_->bounds(Point<int16_t>(0, 0));
    backbounds =
        Rectangle<int16_t>(backbounds.get_left_top() - TOUCH_PAD,
                           backbounds.get_right_bottom() + TOUCH_PAD);

    if (backbounds.contains(cursorpos)
        && back_button_->get_state() != Button::State::DISABLED) {
        if (!clicked) {
            return Cursor::State::CAN_CLICK;
        }

        Sound(Sound::Name::BUTTON_CLICK).play();
        back_button_->set_state(button_pressed(Buttons::BT_BACK));

        return Cursor::State::IDLE;
    }

    // The field converts the pointer itself, because UI::send_cursor pokes the focused one without
    // coming through this window. Going through Textfield::send_cursor rather than testing its
    // bounds by hand is also what re-raises the soft keyboard when an already focused field is
    // tapped again after the keyboard was dismissed.
    if (Cursor::State new_state = namechar_.send_cursor(cursorpos, clicked)) {
        return new_state;
    }

    // The pointer arrives in the interface's units and everything else on the board is laid out on
    // the panel, so those units are converted before the buttons are asked what they cover.
    Point<int16_t> panelpos = Constants::to_panel_space(cursorpos);

    if (gender_ && !charset_) {
        if (style_popup_ != StylePopup::NONE
            && (style_popup_phase_ == StylePopupPhase::CLOSING_FADE
                || style_popup_phase_ == StylePopupPhase::CLOSING_ROLL)) {
            const Point<int16_t> local = panelpos - style_popup_origin();
            const Rectangle<int16_t> popup_bounds(
                Point<int16_t>(),
                Point<int16_t>(STYLE_POPUP_WIDTH, STYLE_POPUP_HEIGHT));

            if (popup_bounds.contains(local)) {
                return Cursor::State::IDLE;
            }

            return UIElement::send_cursor(clicked, panelpos);
        }

        const int16_t name_row = style_name_row_at(panelpos);

        if (name_row >= 0) {
            if (!clicked) {
                return Cursor::State::CAN_CLICK;
            }

            const bool hair = name_row == static_cast<int16_t>(ROW_HAIR);

            if (style_popup_ == (hair ? StylePopup::HAIR : StylePopup::FACE)) {
                begin_close_style_popup();
            } else {
                open_style_popup(hair);
            }

            return Cursor::State::IDLE;
        }

        if (style_popup_ != StylePopup::NONE) {
            const Point<int16_t> local = panelpos - style_popup_origin();
            const Rectangle<int16_t> popup_bounds(
                Point<int16_t>(),
                Point<int16_t>(STYLE_POPUP_WIDTH, STYLE_POPUP_HEIGHT));
            const bool interactive =
                style_popup_phase_ == StylePopupPhase::OPEN;
            const int16_t max_scroll = style_max_scroll();

            if (!clicked) {
                style_scroll_dragging_ = false;

                if (interactive && max_scroll > 0
                    && style_in_scroll_strip(local)) {
                    return Cursor::State::CAN_DRAG;
                }
            } else if (interactive && max_scroll > 0) {
                if (style_scroll_dragging_) {
                    const int16_t span = STYLE_SCROLL_THUMB_MAX_Y
                                         - STYLE_SCROLL_THUMB_MIN_Y;
                    const int32_t travel =
                        local.y() - style_scroll_grab_y_
                        - STYLE_SCROLL_THUMB_MIN_Y;
                    const int16_t row =
                        span > 0
                            ? static_cast<int16_t>(std::lround(
                                  static_cast<double>(travel) * max_scroll
                                  / span))
                            : 0;

                    set_style_scroll_row(row);

                    return Cursor::State::VSCROLL_IDLE;
                }

                if (style_in_scroll_strip(local)) {
                    const int16_t thumb_y = style_thumb_y();

                    if (local.y() >= thumb_y
                        && local.y() < thumb_y + STYLE_SCROLL_THUMB_H) {
                        style_scroll_dragging_ = true;
                        style_scroll_grab_y_ = local.y() - thumb_y;

                        return Cursor::State::VSCROLL_IDLE;
                    }

                    if (local.y() < STYLE_SCROLL_TOP + STYLE_SCROLL_BUTTON_H) {
                        set_style_scroll_row(style_scroll_row_ - 1);

                        return Cursor::State::VSCROLL_IDLE;
                    }

                    if (local.y() >= STYLE_SCROLL_BOTTOM) {
                        set_style_scroll_row(style_scroll_row_ + 1);

                        return Cursor::State::VSCROLL_IDLE;
                    }

                    const int16_t span = STYLE_SCROLL_THUMB_MAX_Y
                                         - STYLE_SCROLL_THUMB_MIN_Y;
                    const int32_t travel =
                        local.y() - (STYLE_SCROLL_THUMB_H / 2)
                        - STYLE_SCROLL_THUMB_MIN_Y;
                    const int16_t row =
                        span > 0
                            ? static_cast<int16_t>(std::lround(
                                  static_cast<double>(travel) * max_scroll
                                  / span))
                            : 0;

                    set_style_scroll_row(row);
                    style_scroll_dragging_ = true;
                    style_scroll_grab_y_ = STYLE_SCROLL_THUMB_H / 2;

                    return Cursor::State::VSCROLL_IDLE;
                }
            }

            if (popup_bounds.contains(local)) {
                if (!interactive) {
                    return Cursor::State::IDLE;
                }

                const int32_t cell = style_cell_at(local);

                if (!clicked) {
                    return cell >= 0 ? Cursor::State::CAN_CLICK : Cursor::State::IDLE;
                }

                if (cell >= 0) {
                    select_style_popup(static_cast<size_t>(cell));
                }

                return Cursor::State::IDLE;
            }

            // A press anywhere else puts the list away and still reaches what it landed on, so the
            // step arrows and buttons underneath keep answering while the picker is open.
            if (clicked) {
                begin_close_style_popup();
            }
        }
    }

    return UIElement::send_cursor(clicked, panelpos);
}

void UIExplorerCreation::send_scroll(double yoffset) {
    if (style_popup_ == StylePopup::NONE
        || style_popup_phase_ != StylePopupPhase::OPEN) {
        return;
    }

    if (style_max_scroll() <= 0) {
        return;
    }

    const Point<int16_t> local =
        Constants::to_panel_space(UI::get().get_cursor_position())
        - style_popup_origin();
    const Rectangle<int16_t> popup_bounds(
        Point<int16_t>(),
        Point<int16_t>(STYLE_POPUP_WIDTH, STYLE_POPUP_HEIGHT));

    if (!popup_bounds.contains(local)) {
        return;
    }

    if (yoffset < 0) {
        set_style_scroll_row(style_scroll_row_ + 1);
    } else if (yoffset > 0) {
        set_style_scroll_row(style_scroll_row_ - 1);
    }
}

void UIExplorerCreation::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed) {
        if (escape) {
            if (style_popup_ != StylePopup::NONE) {
                begin_close_style_popup();
                return;
            }

            button_pressed(Buttons::BT_CHARC_CANCEL);
        } else if (keycode == KeyAction::Id::RETURN) {
            button_pressed(Buttons::BT_CHARC_OK);
        }
    }
}

UIElement::Type UIExplorerCreation::get_type() const {
    return TYPE;
}

void UIExplorerCreation::send_naming_result(bool nameused) {
    if (!named_) {
        if (!nameused) {
            named_ = true;

            std::string cname = namechar_.get_text();
            int32_t cface = current_face_id();
            int32_t chair = hairs_[female_][hair_];
            uint8_t chairc = haircolor_;
            uint8_t cskin = skins_[female_][skin_];
            uint8_t cear = skin_has_ear_options() ? ear_ : 0;
            int32_t ctop = tops_[female_][top_];
            int32_t cbot = bots_[female_][bot_];
            int32_t cshoe = shoes_[female_][shoe_];
            int32_t cwep = weapons_[female_][weapon_];

            fn_create_char(cname,
                           1,
                           cface,
                           chair,
                           chairc,
                           cskin,
                           cear,
                           ctop,
                           cbot,
                           cshoe,
                           cwep,
                           female_);

            Sound(Sound::Name::SCROLL_UP).play();

            UI::get().remove(UIElement::Type::CLASS_CREATION);

            // The new entry is not known yet, so the list itself is only
            // refreshed once AddNewCharEntryHandler has taken it in.
            if (auto charselect = UI::get().get_element<UICharSelect>()) {
                charselect->get().makeactive();
            }
        } else {
            auto onok = [&]() {
                namechar_.set_state(Textfield::State::FOCUSED);

                buttons_[Buttons::BT_CHARC_OK]->set_state(
                    Button::State::NORMAL);
                buttons_[Buttons::BT_CHARC_CANCEL]->set_state(
                    Button::State::NORMAL);
            };

            UI::get().emplace<UILoginNotice>(
                UILoginNotice::Message::NAME_IN_USE,
                onok);
        }
    }
}

Button::State UIExplorerCreation::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_CHARC_OK:
        case Buttons::BT_CHARC_CANCEL:
            if (buttons_[buttonid]->get_state() == Button::State::DISABLED) {
                return Button::State::NORMAL;
            }
            break;
        case Buttons::BT_BACK:
        case Buttons::BT_CHARC_GENDER_M:
        case Buttons::BT_CHARC_GEMDER_F: break;
        default:
            cancel_pending_press();
            return run_button_action(buttonid);
    }

    if (pending_button_ == buttonid) {
        return Button::State::PRESSED;
    }

    cancel_pending_press();

    pending_button_ = buttonid;
    press_ms_ = BUTTON_PRESS_MS;

    if (buttonid == Buttons::BT_BACK) {
        back_button_->set_state(Button::State::PRESSED);
    } else {
        buttons_[buttonid]->set_state(Button::State::PRESSED);
    }

    return Button::State::PRESSED;
}

void UIExplorerCreation::cancel_pending_press() {
    if (pending_button_ == NO_PENDING_BUTTON_) {
        return;
    }

    pending_button_ = NO_PENDING_BUTTON_;
    press_ms_ = 0;
    restore_button_states();
}

void UIExplorerCreation::restore_button_states() {
    buttons_[Buttons::BT_CHARC_OK]->set_state(Button::State::NORMAL);
    buttons_[Buttons::BT_CHARC_CANCEL]->set_state(Button::State::NORMAL);
    buttons_[Buttons::BT_CHARC_GENDER_M]->set_state(Button::State::NORMAL);
    buttons_[Buttons::BT_CHARC_GEMDER_F]->set_state(Button::State::NORMAL);
    back_button_->set_state(Button::State::NORMAL);
}

Button::State UIExplorerCreation::run_button_action(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_CHARC_OK:
            if (!gender_) {
                gender_ = true;

                buttons_[Buttons::BT_CHARC_GENDER_M]->set_active(false);
                buttons_[Buttons::BT_CHARC_GEMDER_F]->set_active(false);

                buttons_[Buttons::BT_CHARC_SKINL]->set_active(true);
                buttons_[Buttons::BT_CHARC_SKINR]->set_active(true);
                buttons_[Buttons::BT_CHARC_EARL]->set_active(true);
                buttons_[Buttons::BT_CHARC_EARR]->set_active(true);

                buttons_[Buttons::BT_CHARC_FACEL]->set_active(true);
                buttons_[Buttons::BT_CHARC_FACER]->set_active(true);
                buttons_[Buttons::BT_CHARC_HAIRL]->set_active(true);
                buttons_[Buttons::BT_CHARC_HAIRR]->set_active(true);
                buttons_[Buttons::BT_CHARC_TOPL]->set_active(true);
                buttons_[Buttons::BT_CHARC_TOPR]->set_active(true);
                buttons_[Buttons::BT_CHARC_BOTL]->set_active(true);
                buttons_[Buttons::BT_CHARC_BOTR]->set_active(true);
                buttons_[Buttons::BT_CHARC_SHOESL]->set_active(true);
                buttons_[Buttons::BT_CHARC_SHOESR]->set_active(true);
                buttons_[Buttons::BT_CHARC_WEPL]->set_active(true);
                buttons_[Buttons::BT_CHARC_WEPR]->set_active(true);

                show_hair_colors(true);
                update_eye_color_row();
                update_ear_row();

                buttons_[Buttons::BT_CHARC_OK]->set_position(
                    Point<int16_t>(523, 425));
                buttons_[Buttons::BT_CHARC_CANCEL]->set_position(
                    Point<int16_t>(597, 425));

                return Button::State::NORMAL;
            } else {
                if (!charset_) {
                    charset_ = true;
                    close_style_popup();

                    buttons_[Buttons::BT_CHARC_SKINL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_SKINR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_EARL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_EARR]->set_active(false);

                    buttons_[Buttons::BT_CHARC_FACEL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_FACER]->set_active(false);
                    buttons_[Buttons::BT_CHARC_HAIRL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_HAIRR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_TOPL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_TOPR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_BOTL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_BOTR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_SHOESL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_SHOESR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_WEPL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_WEPR]->set_active(false);

                    show_hair_colors(false);
                    update_eye_color_row();
                    update_ear_row();

                    buttons_[Buttons::BT_CHARC_OK]->set_position(
                        Point<int16_t>(513, 273));
                    buttons_[Buttons::BT_CHARC_CANCEL]->set_position(
                        Point<int16_t>(587, 273));

                    namechar_.set_state(Textfield::State::FOCUSED);

                    return Button::State::NORMAL;
                }

                if (!named_) {
                    std::string name = namechar_.get_text();

                    if (name.empty()) {
                        return Button::State::NORMAL;
                    }

                    if (name.size() >= 4) {
                        namechar_.set_state(Textfield::State::DISABLED);

                        buttons_[Buttons::BT_CHARC_OK]->set_state(
                            Button::State::DISABLED);
                        buttons_[Buttons::BT_CHARC_CANCEL]->set_state(
                            Button::State::DISABLED);

                        if (check_name(name)) {
                            fn_name_char(name);

                            return Button::State::IDENTITY;
                        }

                        std::function<void()> okhandler = [&]() {
                            namechar_.set_state(Textfield::State::FOCUSED);

                            buttons_[Buttons::BT_CHARC_OK]->set_state(
                                Button::State::NORMAL);
                            buttons_[Buttons::BT_CHARC_CANCEL]->set_state(
                                Button::State::NORMAL);
                        };

                        UI::get().emplace<UILoginNotice>(
                            UILoginNotice::Message::ILLEGAL_NAME,
                            okhandler);

                        return Button::State::NORMAL;
                    }

                    namechar_.set_state(Textfield::State::DISABLED);

                    buttons_[Buttons::BT_CHARC_OK]->set_state(
                        Button::State::DISABLED);
                    buttons_[Buttons::BT_CHARC_CANCEL]->set_state(
                        Button::State::DISABLED);

                    std::function<void()> okhandler = [&]() {
                        namechar_.set_state(Textfield::State::FOCUSED);

                        buttons_[Buttons::BT_CHARC_OK]->set_state(
                            Button::State::NORMAL);
                        buttons_[Buttons::BT_CHARC_CANCEL]->set_state(
                            Button::State::NORMAL);
                    };

                    UI::get().emplace<UILoginNotice>(
                        UILoginNotice::Message::ILLEGAL_NAME,
                        okhandler);

                    return Button::State::IDENTITY;
                }

                return Button::State::NORMAL;
            }
        case BT_BACK:
            close_style_popup();
            Sound(Sound::Name::SCROLL_UP).play();

            UI::get().remove(UIElement::Type::CLASS_CREATION);

            if (auto charselect = UI::get().get_element<UICharSelect>()) {
                charselect->get().makeactive();
            }

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_CANCEL:
            close_style_popup();
            if (charset_) {
                charset_ = false;

                buttons_[Buttons::BT_CHARC_SKINL]->set_active(true);
                buttons_[Buttons::BT_CHARC_SKINR]->set_active(true);
                buttons_[Buttons::BT_CHARC_EARL]->set_active(true);
                buttons_[Buttons::BT_CHARC_EARR]->set_active(true);

                buttons_[Buttons::BT_CHARC_FACEL]->set_active(true);
                buttons_[Buttons::BT_CHARC_FACER]->set_active(true);
                buttons_[Buttons::BT_CHARC_HAIRL]->set_active(true);
                buttons_[Buttons::BT_CHARC_HAIRR]->set_active(true);
                buttons_[Buttons::BT_CHARC_TOPL]->set_active(true);
                buttons_[Buttons::BT_CHARC_TOPR]->set_active(true);
                buttons_[Buttons::BT_CHARC_BOTL]->set_active(true);
                buttons_[Buttons::BT_CHARC_BOTR]->set_active(true);
                buttons_[Buttons::BT_CHARC_SHOESL]->set_active(true);
                buttons_[Buttons::BT_CHARC_SHOESR]->set_active(true);
                buttons_[Buttons::BT_CHARC_WEPL]->set_active(true);
                buttons_[Buttons::BT_CHARC_WEPR]->set_active(true);

                show_hair_colors(true);
                update_eye_color_row();
                update_ear_row();

                buttons_[Buttons::BT_CHARC_OK]->set_position(
                    Point<int16_t>(523, 425));
                buttons_[Buttons::BT_CHARC_CANCEL]->set_position(
                    Point<int16_t>(597, 425));

                namechar_.set_state(Textfield::State::DISABLED);

                return Button::State::NORMAL;
            } else {
                if (gender_) {
                    gender_ = false;

                    buttons_[Buttons::BT_CHARC_GENDER_M]->set_active(true);
                    buttons_[Buttons::BT_CHARC_GEMDER_F]->set_active(true);

                    buttons_[Buttons::BT_CHARC_SKINL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_SKINR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_EARL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_EARR]->set_active(false);

                    buttons_[Buttons::BT_CHARC_FACEL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_FACER]->set_active(false);
                    buttons_[Buttons::BT_CHARC_HAIRL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_HAIRR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_TOPL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_TOPR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_BOTL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_BOTR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_SHOESL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_SHOESR]->set_active(false);
                    buttons_[Buttons::BT_CHARC_WEPL]->set_active(false);
                    buttons_[Buttons::BT_CHARC_WEPR]->set_active(false);

                    show_hair_colors(false);
                    update_eye_color_row();
                    update_ear_row();

                    buttons_[Buttons::BT_CHARC_OK]->set_position(
                        Point<int16_t>(514, 394));
                    buttons_[Buttons::BT_CHARC_CANCEL]->set_position(
                        Point<int16_t>(590, 394));

                    return Button::State::NORMAL;
                }

                run_button_action(Buttons::BT_BACK);

                return Button::State::NORMAL;
            }
        case Buttons::BT_CHARC_FACEL: {
            const size_t count = face_styles_[female_].size();

            if (count > 0) {
                set_face((face_ > 0) ? face_ - 1 : count - 1);
            }

            return Button::State::NORMAL;
        }
        case Buttons::BT_CHARC_FACER: {
            const size_t count = face_styles_[female_].size();

            if (count > 0) {
                set_face((face_ < count - 1) ? face_ + 1 : 0);
            }

            return Button::State::NORMAL;
        }
        case Buttons::BT_CHARC_EYECOLORL:
        case Buttons::BT_CHARC_EYECOLORR: {
            if (face_offsets_.size() <= 1) {
                return Button::State::NORMAL;
            }

            auto it = std::find(face_offsets_.begin(),
                                face_offsets_.end(),
                                facecolor_);

            if (it == face_offsets_.end()) {
                set_face_color(face_offsets_.front());
                return Button::State::NORMAL;
            }

            if (buttonid == Buttons::BT_CHARC_EYECOLORL) {
                it = (it == face_offsets_.begin())
                         ? face_offsets_.end() - 1
                         : it - 1;
            } else {
                ++it;

                if (it == face_offsets_.end()) {
                    it = face_offsets_.begin();
                }
            }

            set_face_color(*it);

            return Button::State::NORMAL;
        }
        case Buttons::BT_CHARC_HAIRL:
            set_hair((hair_ > 0) ? hair_ - 1 : hairs_[female_].size() - 1);

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_HAIRR:
            set_hair((hair_ < hairs_[female_].size() - 1) ? hair_ + 1 : 0);

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_HAIRC0:
        case Buttons::BT_CHARC_HAIRC1:
        case Buttons::BT_CHARC_HAIRC2:
        case Buttons::BT_CHARC_HAIRC3:
        case Buttons::BT_CHARC_HAIRC4:
        case Buttons::BT_CHARC_HAIRC5:
        case Buttons::BT_CHARC_HAIRC6:
        case Buttons::BT_CHARC_HAIRC7:
            // Each chip carries the colour it shows, so the button is the offset itself and not a
            // step through a shared series.
            set_hair_color(static_cast<uint8_t>(buttonid
                                                - Buttons::BT_CHARC_HAIRC0));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_SKINL:
            skin_ = (skin_ > 0) ? skin_ - 1 : skins_[female_].size() - 1;
            newchar_.set_body(skins_[female_][skin_]);
            bodyname_.change_text(newchar_.get_body()->get_name());
            update_ear_row();

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_SKINR:
            skin_ = (skin_ < skins_[female_].size() - 1) ? skin_ + 1 : 0;
            newchar_.set_body(skins_[female_][skin_]);
            bodyname_.change_text(newchar_.get_body()->get_name());
            update_ear_row();

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_EARL:
        case Buttons::BT_CHARC_EARR:
            if (!skin_has_ear_options()) {
                return Button::State::NORMAL;
            }
            ear_ = static_cast<uint8_t>(
                buttonid == Buttons::BT_CHARC_EARL ? (ear_ + EAR_COUNT - 1) % EAR_COUNT
                                                   : (ear_ + 1) % EAR_COUNT);
            newchar_.set_ear(ear_);
            update_ear_row();

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_TOPL:
            top_ = (top_ > 0) ? top_ - 1 : tops_[female_].size() - 1;
            newchar_.add_equip(tops_[female_][top_]);
            topname_.change_text(get_equipname(EquipSlot::Id::TOP));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_TOPR:
            top_ = (top_ < tops_[female_].size() - 1) ? top_ + 1 : 0;
            newchar_.add_equip(tops_[female_][top_]);
            topname_.change_text(get_equipname(EquipSlot::Id::TOP));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_BOTL:
            bot_ = (bot_ > 0) ? bot_ - 1 : bots_[female_].size() - 1;
            newchar_.add_equip(bots_[female_][bot_]);
            botname_.change_text(get_equipname(EquipSlot::Id::BOTTOM));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_BOTR:
            bot_ = (bot_ < bots_[female_].size() - 1) ? bot_ + 1 : 0;
            newchar_.add_equip(bots_[female_][bot_]);
            botname_.change_text(get_equipname(EquipSlot::Id::BOTTOM));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_SHOESL:
            shoe_ = (shoe_ > 0) ? shoe_ - 1 : shoes_[female_].size() - 1;
            newchar_.add_equip(shoes_[female_][shoe_]);
            shoename_.change_text(get_equipname(EquipSlot::Id::SHOES));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_SHOESR:
            shoe_ = (shoe_ < shoes_[female_].size() - 1) ? shoe_ + 1 : 0;
            newchar_.add_equip(shoes_[female_][shoe_]);
            shoename_.change_text(get_equipname(EquipSlot::Id::SHOES));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_WEPL:
            weapon_ =
                (weapon_ > 0) ? weapon_ - 1 : weapons_[female_].size() - 1;
            newchar_.add_equip(weapons_[female_][weapon_]);
            wepname_.change_text(get_equipname(EquipSlot::Id::WEAPON));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_WEPR:
            weapon_ =
                (weapon_ < weapons_[female_].size() - 1) ? weapon_ + 1 : 0;
            newchar_.add_equip(weapons_[female_][weapon_]);
            wepname_.change_text(get_equipname(EquipSlot::Id::WEAPON));

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_GENDER_M:
            close_style_popup();
            female_ = false;
            randomize_look();

            return Button::State::NORMAL;
        case Buttons::BT_CHARC_GEMDER_F:
            close_style_popup();
            female_ = true;
            randomize_look();

            return Button::State::NORMAL;
    }

    return Button::State::PRESSED;
}

void UIExplorerCreation::randomize_look() {
    if (face_styles_[female_].empty() || hairs_[female_].empty()
        || skins_[female_].empty()) {
        // A table emptied on purpose leaves nothing to offer; the page stays on whatever look it
        // already had rather than picking out of an empty list.
        return;
    }

    skin_ = randomizer_.next_int(skins_[female_].size());
    ear_ = skin_has_ear_options()
               ? static_cast<uint8_t>(randomizer_.next_int(EAR_COUNT))
               : 0;
    face_ = randomizer_.next_int(face_styles_[female_].size());
    const auto &palettes = face_palettes_[female_ ? 1 : 0];
    auto palette = palettes.find(face_styles_[female_][face_]);

    if (palette != palettes.end() && !palette->second.empty()) {
        facecolor_ = palette->second[randomizer_.next_int(
            palette->second.size())];
    }

    top_ = randomizer_.next_int(tops_[female_].size());
    bot_ = randomizer_.next_int(bots_[female_].size());
    shoe_ = randomizer_.next_int(shoes_[female_].size());
    weapon_ = randomizer_.next_int(weapons_[female_].size());

    newchar_.set_body(skins_[female_][skin_]);
    newchar_.set_ear(ear_);
    set_face(face_);
    set_hair(randomizer_.next_int(hairs_[female_].size()));
    newchar_.add_equip(tops_[female_][top_]);
    newchar_.add_equip(bots_[female_][bot_]);
    newchar_.add_equip(shoes_[female_][shoe_]);
    newchar_.add_equip(weapons_[female_][weapon_]);

    bodyname_.change_text(newchar_.get_body()->get_name());
    facename_.change_text(newchar_.get_face()->get_name());
    topname_.change_text(get_equipname(EquipSlot::Id::TOP));
    botname_.change_text(get_equipname(EquipSlot::Id::BOTTOM));
    shoename_.change_text(get_equipname(EquipSlot::Id::SHOES));
    wepname_.change_text(get_equipname(EquipSlot::Id::WEAPON));
    update_ear_row();
}

void UIExplorerCreation::set_face(size_t style_index) {
    if (face_styles_[female_].empty()) {
        face_ = 0;
        face_offsets_.clear();
        update_eye_color_row();
        return;
    }

    if (style_index >= face_styles_[female_].size()) {
        style_index = 0;
    }

    face_ = style_index;
    int32_t style = face_styles_[female_][face_];
    const auto &palettes = face_palettes_[female_ ? 1 : 0];
    auto palette = palettes.find(style);

    face_offsets_ = palette != palettes.end()
                        ? palette->second
                        : std::vector<uint8_t>{};

    if (std::find(face_offsets_.begin(), face_offsets_.end(), facecolor_)
        == face_offsets_.end()) {
        facecolor_ = face_offsets_.empty() ? 0 : face_offsets_.front();
    }

    newchar_.set_face(style + (100 * facecolor_));
    facename_.change_text(newchar_.get_face()->get_name());
    update_eye_color_row();
}

void UIExplorerCreation::set_face_color(uint8_t color) {
    if (std::find(face_offsets_.begin(), face_offsets_.end(), color)
        == face_offsets_.end()) {
        return;
    }

    facecolor_ = color;
    int32_t style = face_styles_[female_][face_];
    newchar_.set_face(style + (100 * facecolor_));
    facename_.change_text(newchar_.get_face()->get_name());
    update_eye_color_row();
}

bool UIExplorerCreation::eye_color_selectable() const {
    return face_offsets_.size() > 1;
}

bool UIExplorerCreation::skin_has_ear_options() const {
    return !skins_[female_].empty()
           && Body::has_ear_options(skins_[female_][skin_]);
}

void UIExplorerCreation::update_ear_row() {
    const bool enabled = skin_has_ear_options();

    for (uint16_t id : {static_cast<uint16_t>(Buttons::BT_CHARC_EARL),
                        static_cast<uint16_t>(Buttons::BT_CHARC_EARR)}) {
        auto button = buttons_.find(id);

        if (button != buttons_.end() && button->second) {
            button->second->set_state(enabled ? Button::State::NORMAL
                                              : Button::State::DISABLED);
        }
    }

    rowlabels_[ROW_EAR].change_color(enabled ? Color::Name::OPTIONLABEL
                                             : Color::Name::LIGHTGREY);
    earpair_.change_color(enabled ? Color::Name::BLACK
                                  : Color::Name::LIGHTGREY);
    constexpr size_t count = sizeof(UIStrings::Creation::EAR_TYPES)
                             / sizeof(UIStrings::Creation::EAR_TYPES[0]);
    earpair_.change_text(
        enabled ? UIStrings::text(UIStrings::Creation::EAR_TYPES[ear_ < count ? ear_ : 0])
                : "--");
}

void UIExplorerCreation::update_eye_color_row() {
    const bool shown = gender_ && !charset_;
    const bool enabled = eye_color_selectable();

    for (uint16_t id : {static_cast<uint16_t>(Buttons::BT_CHARC_EYECOLORL),
                        static_cast<uint16_t>(Buttons::BT_CHARC_EYECOLORR)}) {
        auto button = buttons_.find(id);

        if (button != buttons_.end() && button->second) {
            button->second->set_active(shown);
            button->second->set_state(enabled ? Button::State::NORMAL
                                              : Button::State::DISABLED);
        }
    }

    rowlabels_[ROW_EYE].change_color(enabled ? Color::Name::OPTIONLABEL
                                             : Color::Name::LIGHTGREY);
    eyecolorname_.change_color(enabled ? Color::Name::BLACK
                                       : Color::Name::LIGHTGREY);
    eyecolorname_.change_text(enabled ? face_color_name(facecolor_) : "--");
}

int32_t UIExplorerCreation::current_face_id() const {
    if (face_styles_[female_].empty()) {
        return 0;
    }

    return face_styles_[female_][face_] + (100 * facecolor_);
}

void UIExplorerCreation::set_hair(size_t hair_index) {
    hair_ = hair_index;

    int32_t style = hairs_[female_][hair_];

    hair_offsets_ = hair_palette(style);

    if (std::find(hair_offsets_.begin(), hair_offsets_.end(), haircolor_)
        == hair_offsets_.end()) {
        haircolor_ = hair_offsets_.empty() ? 0 : hair_offsets_.front();
    }

    newchar_.set_hair(style + haircolor_);
    hairname_.change_text(newchar_.get_hair()->get_name());

    // The chips only stand for anything while the look step is on screen; picking a style decides
    // which of them are there at all.
    show_hair_colors(gender_ && !charset_);
}

void UIExplorerCreation::set_hair_color(uint8_t color) {
    if (std::find(hair_offsets_.begin(), hair_offsets_.end(), color)
        == hair_offsets_.end()) {
        return;
    }

    haircolor_ = color;

    newchar_.set_hair(hairs_[female_][hair_] + color);
}

void UIExplorerCreation::show_hair_colors(bool show) {
    for (uint8_t color = 0; color < 8; color++) {
        bool has_color = std::find(hair_offsets_.begin(),
                                   hair_offsets_.end(),
                                   color)
                         != hair_offsets_.end();

        buttons_[Buttons::BT_CHARC_HAIRC0 + color]->set_active(show
                                                              && has_color);
    }
}

Point<int16_t> UIExplorerCreation::style_popup_origin() const {
    return position_ + STYLE_POPUP_POS;
}

int16_t UIExplorerCreation::style_name_row_at(Point<int16_t> panelpos) const {
    if (!gender_ || charset_) {
        return -1;
    }

    for (size_t row : {ROW_FACE, ROW_HAIR}) {
        const Point<int16_t> lt = position_
                                  + Point<int16_t>(STYLE_NAME_LEFT,
                                                   STYLE_NAME_TOP
                                                       + static_cast<int16_t>(
                                                           row * 18));
        const Point<int16_t> rb = position_
                                  + Point<int16_t>(STYLE_NAME_RIGHT,
                                                   STYLE_NAME_TOP
                                                       + STYLE_NAME_HEIGHT
                                                       + static_cast<int16_t>(
                                                           row * 18));

        if (Rectangle<int16_t>(lt, rb).contains(panelpos)) {
            return static_cast<int16_t>(row);
        }
    }

    return -1;
}

int32_t UIExplorerCreation::style_cell_at(Point<int16_t> local) const {
    const Point<int16_t> relative = local - STYLE_GRID_ORIGIN;

    if (relative.x() < 0 || relative.y() < 0) {
        return -1;
    }

    const int16_t column = relative.x() / STYLE_CELL_PITCH.x();
    const int16_t row = relative.y() / STYLE_CELL_PITCH.y();

    if (column >= STYLE_COLUMNS || row >= STYLE_VISIBLE_ROWS) {
        return -1;
    }

    const size_t count = style_popup_ == StylePopup::HAIR
                             ? hairs_[female_].size()
                             : face_styles_[female_].size();
    const size_t index =
        (static_cast<size_t>(style_scroll_row_) + row) * STYLE_COLUMNS
        + column;

    return index < count ? static_cast<int32_t>(index) : -1;
}

int16_t UIExplorerCreation::style_total_rows() const {
    const size_t count = style_popup_ == StylePopup::HAIR
                             ? hairs_[female_].size()
                             : face_styles_[female_].size();

    return static_cast<int16_t>((count + STYLE_COLUMNS - 1) / STYLE_COLUMNS);
}

int16_t UIExplorerCreation::style_max_scroll() const {
    return std::max<int16_t>(0, style_total_rows() - STYLE_VISIBLE_ROWS);
}

int16_t UIExplorerCreation::style_thumb_y() const {
    const int16_t max_scroll = style_max_scroll();

    if (max_scroll <= 0) {
        return STYLE_SCROLL_THUMB_MIN_Y;
    }

    const int32_t span =
        STYLE_SCROLL_THUMB_MAX_Y - STYLE_SCROLL_THUMB_MIN_Y;

    return static_cast<int16_t>(
        STYLE_SCROLL_THUMB_MIN_Y
        + static_cast<int32_t>(style_scroll_row_) * span / max_scroll);
}

void UIExplorerCreation::set_style_scroll_row(int16_t row) {
    style_scroll_row_ =
        std::max<int16_t>(0, std::min<int16_t>(row, style_max_scroll()));
    update_style_page_label();
}

void UIExplorerCreation::update_style_page_label() {
    const int16_t total_rows = style_total_rows();
    const int16_t page = std::min<int16_t>(
        static_cast<int16_t>(std::max<int16_t>(0, style_scroll_row_)
                             + STYLE_VISIBLE_ROWS),
        total_rows);
    style_page_label_.change_text(std::to_string(page) + "/"
                                  + std::to_string(total_rows));
}

bool UIExplorerCreation::style_in_scroll_strip(Point<int16_t> local) const {
    constexpr int16_t TOUCH_PAD = 6;
    const int16_t left = STYLE_SCROLL_X - TOUCH_PAD;
    const int16_t right = STYLE_SCROLL_X + 8 + TOUCH_PAD;
    const int16_t top = STYLE_SCROLL_TOP - TOUCH_PAD;
    const int16_t bottom = STYLE_SCROLL_BOTTOM + STYLE_SCROLL_BUTTON_H;

    return local.x() >= left && local.x() <= right && local.y() >= top
           && local.y() <= bottom;
}

void UIExplorerCreation::draw_style_scrollbar(Point<int16_t> origin,
                                              float alpha) const {
    if (alpha <= 0.0f) {
        return;
    }

    const Color tint(1.0f, 1.0f, 1.0f, alpha);

    for (int16_t y = STYLE_SCROLL_TOP + STYLE_SCROLL_BUTTON_H;
         y < STYLE_SCROLL_BOTTOM;
         y += STYLE_SCROLL_BUTTON_H) {
        style_scroll_track_.draw(
            DrawArgument(origin + Point<int16_t>(STYLE_SCROLL_X, y), tint));
    }

    style_scroll_prev_.draw(DrawArgument(
        origin + Point<int16_t>(STYLE_SCROLL_X, STYLE_SCROLL_TOP), tint));
    style_scroll_next_.draw(DrawArgument(
        origin + Point<int16_t>(STYLE_SCROLL_X, STYLE_SCROLL_BOTTOM), tint));

    if (style_max_scroll() > 0) {
        style_scroll_thumb_.draw(DrawArgument(
            origin + Point<int16_t>(STYLE_SCROLL_X, style_thumb_y()), tint));
    }
}

void UIExplorerCreation::open_style_popup(bool hair) {
    const size_t count =
        hair ? hairs_[female_].size() : face_styles_[female_].size();

    if (count == 0) {
        close_style_popup();
        return;
    }

    Sound(Sound::Name::BUTTON_CLICK).play();

    const bool was_closed = style_popup_ == StylePopup::NONE
                            || style_popup_phase_ == StylePopupPhase::CLOSING_FADE
                            || style_popup_phase_ == StylePopupPhase::CLOSING_ROLL;

    style_popup_ = hair ? StylePopup::HAIR : StylePopup::FACE;

    if (was_closed) {
        style_popup_phase_ = StylePopupPhase::OPENING;
        style_popup_content_ = 0.0f;
        style_scroll_frame_ = 0;
        style_scroll_frame_ms_ = style_scroll_delays_[0];
    }

    const size_t current = hair ? hair_ : face_;
    const int16_t total_rows = style_total_rows();
    const int16_t max_scroll =
        std::max<int16_t>(0, total_rows - STYLE_VISIBLE_ROWS);
    const int16_t current_row =
        static_cast<int16_t>(current / STYLE_COLUMNS);
    int16_t start = current_row - STYLE_VISIBLE_ROWS / 2;
    start = std::max<int16_t>(0, std::min<int16_t>(start, max_scroll));

    style_scroll_row_ = start;
    style_scroll_dragging_ = false;
    update_style_page_label();
}

void UIExplorerCreation::close_style_popup() {
    style_popup_ = StylePopup::NONE;
    style_popup_phase_ = StylePopupPhase::OPEN;
    style_popup_content_ = 0.0f;
    style_scroll_frame_ = 2;
    style_scroll_frame_ms_ = 0;
    style_scroll_row_ = 0;
    style_scroll_dragging_ = false;
}

void UIExplorerCreation::begin_close_style_popup() {
    if (style_popup_ == StylePopup::NONE
        || style_popup_phase_ == StylePopupPhase::CLOSING_FADE
        || style_popup_phase_ == StylePopupPhase::CLOSING_ROLL) {
        return;
    }

    style_popup_phase_ = StylePopupPhase::CLOSING_FADE;
    style_scroll_dragging_ = false;
}

void UIExplorerCreation::select_style_popup(size_t index) {
    if (style_popup_ == StylePopup::HAIR) {
        if (index >= hairs_[female_].size()) {
            return;
        }

        Sound(Sound::Name::BUTTON_CLICK).play();
        set_hair(index);
    } else if (style_popup_ == StylePopup::FACE) {
        if (index >= face_styles_[female_].size()) {
            return;
        }

        Sound(Sound::Name::BUTTON_CLICK).play();
        set_face(index);
    }
}

const UIExplorerCreation::HairPreview &UIExplorerCreation::hair_preview(
    int32_t hairid) const {
    auto iter = hair_previews_.find(hairid);

    if (iter != hair_previews_.end()) {
        return iter->second;
    }

    HairPreview preview;
    const int32_t color = hairid % 10;
    img::node node =
        img::wz::character["Hair"]["000" + std::to_string(hairid) + ".img"];

    if (!node) {
        node = img::wz::character["Hair"]["000"
                                       + std::to_string(hairid - color) + ".img"];
    }

    Texture::ColorLut lut;

    if (node) {
        img::node encoded = node["_palette"][color];
        lut = Texture::decode_color_lut(encoded.get_string());
    }

    Texture::TintCache tinted;
    img::node frame = node["stand1"]["0"];

    if (frame) {
        auto layer = [&](const char *name) -> Texture {
            img::node layernode = frame[name];

            if (!layernode
                || layernode.data_type() != img::node::type::bitmap) {
                return Texture();
            }

            Texture texture =
                lut.size() > 1 ? Texture(layernode, lut, tinted)
                               : Texture(layernode);
            Point<int16_t> brow = layernode["map"]["brow"];
            texture.shift(preview_face_pos_ - brow);

            return texture;
        };

        preview.below_body = layer("hairBelowBody");
        preview.front = layer("hair");
        preview.over_head = layer("hairOverHead");
    }

    return hair_previews_.emplace(hairid, std::move(preview)).first->second;
}

const UIExplorerCreation::FacePreview &UIExplorerCreation::face_preview(
    int32_t faceid) const {
    auto iter = face_previews_.find(faceid);

    if (iter != face_previews_.end()) {
        return iter->second;
    }

    FacePreview preview;
    const int32_t color = (faceid / 100) % 10;
    const int32_t style = faceid - color * 100;
    img::node node =
        img::wz::character["Face"]["000" + std::to_string(faceid) + ".img"];

    if (!node) {
        node = img::wz::character["Face"]["000" + std::to_string(style) + ".img"];
    }

    Texture::ColorLut lut;

    if (node) {
        img::node encoded = node["_palette"][color];
        lut = Texture::decode_color_lut(encoded.get_string());
    }

    Texture::TintCache tinted;
    img::node canvas = node["default"]["face"];

    if (canvas) {
        preview.texture = lut.size() > 1
                              ? Texture(canvas, lut, tinted)
                              : Texture(canvas);
        Point<int16_t> brow = canvas["map"]["brow"];
        preview.texture.shift(-brow);
    }

    return face_previews_.emplace(faceid, std::move(preview)).first->second;
}

void UIExplorerCreation::draw_style_popup() const {
    const Point<int16_t> origin = style_popup_origin();

    // One close frame (scroll/1/1) is 250px wide with the 242px artwork left-aligned and trailing
    // transparent padding. Scale every frame by the same 242px reference so that padding does not
    // squeeze that frame and make the right edge jump during the roll-up animation.
    auto draw_scroll = [&](const Texture &scroll) {
        const int16_t width = static_cast<int16_t>(std::lround(
            static_cast<double>(STYLE_POPUP_WIDTH) * scroll.width()
            / STYLE_SCROLL_ART_WIDTH));
        scroll.draw(DrawArgument(
            origin, Point<int16_t>(width, scroll.height())));
    };

    if (style_popup_phase_ == StylePopupPhase::CLOSING_ROLL) {
        const int8_t frame = std::clamp<int8_t>(
            style_scroll_frame_,
            0,
            static_cast<int8_t>(style_scroll_close_frames_.size() - 1));
        draw_scroll(style_scroll_close_frames_[frame]);

        return;
    }

    const int8_t frame = std::clamp<int8_t>(style_scroll_frame_, 0, 2);
    draw_scroll(style_scroll_frames_[frame]);

    // Frame 0 is the rolled bar; the picker's contents appear once the scroll opens.
    if (style_popup_phase_ != StylePopupPhase::OPEN
        && style_popup_phase_ != StylePopupPhase::CLOSING_FADE) {
        return;
    }

    const float alpha =
        std::max(0.0f, std::min(1.0f, style_popup_content_));

    if (alpha <= 0.0f) {
        return;
    }

    style_page_label_.draw(
        origin + Point<int16_t>(STYLE_POPUP_WIDTH, STYLE_PAGE_LABEL_TOP),
        alpha);

    if (skins_[female_].empty()) {
        draw_style_scrollbar(origin, alpha);

        return;
    }

    const bool hair = style_popup_ == StylePopup::HAIR;
    const std::vector<int32_t> &styles =
        hair ? hairs_[female_] : face_styles_[female_];
    const size_t count = styles.size();

    preview_look_.set_body(skins_[female_][skin_]);
    preview_look_.set_ear(ear_);
    const Body *head_body = preview_look_.get_body();

    const bool has_face = !face_styles_[female_].empty();
    const int32_t equipped_faceid =
        has_face ? face_styles_[female_][face_] + (100 * facecolor_) : 0;

    for (int16_t row = 0; row < STYLE_VISIBLE_ROWS; row++) {
        for (int16_t column = 0; column < STYLE_COLUMNS; column++) {
            const size_t index =
                (static_cast<size_t>(style_scroll_row_) + row) * STYLE_COLUMNS
                + column;

            if (index >= count) {
                continue;
            }

            const Point<int16_t> cell =
                origin + STYLE_GRID_ORIGIN
                + Point<int16_t>(column * STYLE_CELL_PITCH.x(),
                                 row * STYLE_CELL_PITCH.y());
            const bool selected =
                hair ? (index == hair_) : (index == face_);

            if (selected) {
                style_white_.draw(DrawArgument(
                    cell + Point<int16_t>(2, 1),
                    cell + Point<int16_t>(2, 1),
                    Point<int16_t>(STYLE_CELL_PITCH.x() - 4,
                                   STYLE_CELL_PITCH.y() - 3),
                    1.0f,
                    1.0f,
                    Color(1.0f, 0.62f, 0.12f, 0.25f * alpha),
                    0.0f));
            }

            const int16_t head_bottom =
                hair ? static_cast<int16_t>(
                           STYLE_HAIR_PREVIEW_ANCHOR.y()
                           - std::lround(29 * STYLE_HAIR_PREVIEW_SCALE))
                     : static_cast<int16_t>(STYLE_FACE_PREVIEW_ANCHOR.y() - 29);
            const int16_t shadow_width = hair ? 32 : 38;
            const Point<int16_t> shadow_pos(
                cell.x() + (STYLE_CELL_PITCH.x() - shadow_width) / 2,
                cell.y() + head_bottom - 4);
            auto draw_shadow = [&]() {
                style_shadow_.draw(
                    DrawArgument(shadow_pos, Point<int16_t>(shadow_width, 8))
                    + (0.75f * alpha));
            };

            if (hair) {
                const Point<int16_t> anchor =
                    cell + STYLE_HAIR_PREVIEW_ANCHOR;
                const DrawArgument args(anchor,
                                        anchor,
                                        -STYLE_HAIR_PREVIEW_SCALE,
                                        STYLE_HAIR_PREVIEW_SCALE,
                                        alpha);
                const int32_t style = styles[index];
                const std::vector<uint8_t> &palette = hair_palette(style);
                uint8_t color = haircolor_;

                if (std::find(palette.begin(), palette.end(), color)
                    == palette.end()) {
                    color = palette.empty() ? 0 : palette.front();
                }

                const HairPreview &preview = hair_preview(style + color);

                if (preview.below_body.is_valid()) {
                    preview.below_body.draw(args);
                }

                draw_shadow();

                if (head_body) {
                    head_body->draw(Stance::Id::STAND1,
                                    Body::Layer::HEAD,
                                    0,
                                    args);
                }

                // The current face goes on the preview so the hair can be judged on the look the
                // player already has, not just on a blank head.
                if (has_face) {
                    const FacePreview &face = face_preview(equipped_faceid);

                    if (face.texture.is_valid()) {
                        DrawArgument faceargs =
                            args
                            + DrawArgument{preview_face_pos_,
                                           false,
                                           Point<int16_t>{}};
                        face.texture.draw(faceargs);
                    }
                }

                if (head_body) {
                    head_body->draw(Stance::Id::STAND1,
                                    Body::Layer::EARS,
                                    0,
                                    args);
                }

                if (preview.front.is_valid()) {
                    preview.front.draw(args);
                }

                if (preview.over_head.is_valid()) {
                    preview.over_head.draw(args);
                }

                if (head_body) {
                    head_body->draw(Stance::Id::STAND1,
                                    Body::Layer::EARS_OVER_HAIR,
                                    0,
                                    args);
                }
            } else {
                const Point<int16_t> anchor =
                    cell + STYLE_FACE_PREVIEW_ANCHOR;
                const DrawArgument args(anchor,
                                        anchor,
                                        -1.0f,
                                        1.0f,
                                        alpha);
                const int32_t style = styles[index];
                const auto &palettes = face_palettes_[female_ ? 1 : 0];
                auto palette = palettes.find(style);
                uint8_t color = facecolor_;

                if (palette == palettes.end()
                    || std::find(palette->second.begin(),
                                 palette->second.end(),
                                 color)
                           == palette->second.end()) {
                    color = palette != palettes.end()
                                    && !palette->second.empty()
                                ? palette->second.front()
                                : 0;
                }

                const FacePreview &preview =
                    face_preview(style + (100 * color));

                draw_shadow();

                if (head_body) {
                    head_body->draw(Stance::Id::STAND1,
                                    Body::Layer::HEAD,
                                    0,
                                    args);
                }

                if (preview.texture.is_valid()) {
                    DrawArgument faceargs =
                        args
                        + DrawArgument{preview_face_pos_,
                                       false,
                                       Point<int16_t>{}};
                    preview.texture.draw(faceargs);
                }

                if (head_body) {
                    head_body->draw(Stance::Id::STAND1,
                                    Body::Layer::EARS,
                                    0,
                                    args);
                    head_body->draw(Stance::Id::STAND1,
                                    Body::Layer::EARS_OVER_HAIR,
                                    0,
                                    args);
                }
            }
        }
    }

    draw_style_scrollbar(origin, alpha);
}

bool UIExplorerCreation::check_name(const std::string &name) const {
    img::node ForbiddenName = img::wz::etc["ForbiddenName.img"];

    for (const auto &forbiddenName : ForbiddenName) {
        std::string lName = to_lower(name);
        std::string fName = to_lower(forbiddenName);

        if (lName.find(fName) != std::string::npos) {
            return false;
        }
    }

    return true;
}

std::string UIExplorerCreation::to_lower(std::string value) const {
    std::transform(value.begin(), value.end(), value.begin(), ::tolower);

    return value;
}

const std::string &UIExplorerCreation::get_equipname(EquipSlot::Id slot) const {
    if (int32_t item_id = newchar_.get_equips().get_equip(slot)) {
        return ItemData::get(item_id).get_name();
    }

    static const std::string &nullstr = UIStrings::Login::UNKNOWN_EQUIP_NAME;

    return nullstr;
}
}  // namespace ms