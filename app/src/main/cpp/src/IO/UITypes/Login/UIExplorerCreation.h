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

#include <array>
#include <map>

#include "../../Character/Look/CharLook.h"
#include "../../Template/BoolPair.h"
#include "../Components/Textfield.h"
#include "../UIElement.h"

namespace ms {
class UIExplorerCreation : public UIElement {
public:
    static constexpr Type TYPE = UIElement::Type::CLASS_CREATION;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;

    UIExplorerCreation();

    void draw(float inter) const override;

    void update() override;

    Cursor::State send_cursor(bool clicked, Point<int16_t> cursorpos) override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

    void send_naming_result(bool nameused);

    // The styles the server will accept for this account, sent along with the character list. The
    // creation page can be built at any time after that, so the lists outlive any one instance.
    static void set_available_styles(BoolPair<std::vector<int32_t>> faces,
                                     BoolPair<std::vector<int32_t>> hairs);

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    void randomize_look();

    Button::State run_button_action(uint16_t buttonid);

    void restore_button_states();

    void cancel_pending_press();

    // Taking a style also takes its palette: the colours one style has art for are not the colours
    // the next has, and the chip buttons are numbered after the colour offset in the art's id.
    void set_hair(size_t hair_index);

    void set_hair_color(uint8_t color);

    void show_hair_colors(bool show);

    // A face id is its style plus one hundred times the eye colour (0..8). The face arrows step
    // styles; the eye row steps the colours the current style has art for.
    void set_face(size_t style_index);

    void set_face_color(uint8_t color);

    void update_eye_color_row();

    // Ear choice exists only for skins whose head art splits the ears out; the other skins
    // keep their ears baked into the head canvas and get the row greyed out.
    void update_ear_row();

    bool skin_has_ear_options() const;

    bool eye_color_selectable() const;

    int32_t current_face_id() const;

    const std::string &get_equipname(EquipSlot::Id slot) const;

    bool check_name(const std::string &name) const;

    std::string to_lower(std::string value) const;

    enum Buttons : uint16_t {
        BT_BACK,
        BT_CHARC_OK,
        BT_CHARC_CANCEL,
        BT_CHARC_FACEL,
        BT_CHARC_FACER,
        BT_CHARC_HAIRL,
        BT_CHARC_HAIRR,
        BT_CHARC_SKINL,
        BT_CHARC_SKINR,
        BT_CHARC_EARL,
        BT_CHARC_EARR,
        BT_CHARC_TOPL,
        BT_CHARC_TOPR,
        BT_CHARC_BOTL,
        BT_CHARC_BOTR,
        BT_CHARC_SHOESL,
        BT_CHARC_SHOESR,
        BT_CHARC_WEPL,
        BT_CHARC_WEPR,
        BT_CHARC_GENDER_M,
        BT_CHARC_GEMDER_F,
        BT_CHARC_HAIRC0,
        BT_CHARC_HAIRC1,
        BT_CHARC_HAIRC2,
        BT_CHARC_HAIRC3,
        BT_CHARC_HAIRC4,
        BT_CHARC_HAIRC5,
        BT_CHARC_HAIRC6,
        BT_CHARC_HAIRC7,
        BT_CHARC_EYECOLORL,
        BT_CHARC_EYECOLORR
    };

    enum GenderButtons : uint8_t {
        GENDER_BACKGROUND,
        GENDER_HEAD,
        GENDER_TOP,
        GENDER_MID,
        GENDER_BOTTOM
    };

    std::vector<Sprite> sprites_lookboard_;
    std::vector<Sprite> sprites_gender_select_;
    std::vector<Sprite> sprites_keytype_;

    // Split out of sprites_ because the board is the only thing that goes onto the panel: these are
    // the backdrop and the screen's own furniture, which stay on the interface under it. They are
    // updated by hand since they are no longer in the base list that UIElement::update() walks.
    Sprite scenery_;
    std::vector<Sprite> sprites_pinned_;
    // Out of buttons_ for the same reason: the arrow is pinned to the corner of the screen, so it is
    // drawn and hit-tested in the interface's units instead of the panel's, and UIElement's cursor
    // loop never sees it.
    std::unique_ptr<Button> back_button_;
    Texture sky_;
    Texture cloud_;
    float cloudfx_;
    Texture nameboard_;
    Textfield namechar_;
    CharLook newchar_;
    Randomizer randomizer_;

    BoolPair<std::vector<uint8_t>> skins_;
    BoolPair<std::vector<int32_t>> face_styles_;
    std::array<std::map<int32_t, std::vector<uint8_t>>, 2> face_palettes_;
    std::vector<uint8_t> face_offsets_;
    uint8_t facecolor_;
    BoolPair<std::vector<int32_t>> hairs_;
    BoolPair<std::vector<int32_t>> tops_;
    BoolPair<std::vector<int32_t>> bots_;
    BoolPair<std::vector<int32_t>> shoes_;
    BoolPair<std::vector<int32_t>> weapons_;

    // The colour offsets the currently selected style has art for, and which of them is on. The
    // offset is the last digit of the hair id, so this is the value the preview and the packet take.
    std::vector<uint8_t> hair_offsets_;
    uint8_t haircolor_;

    bool gender_;
    bool charset_;
    bool named_;
    bool female_;
    static constexpr uint16_t NO_PENDING_BUTTON_ = 0xFFFF;
    // Button wearing its pressed art while waiting out the press hold. Touch fires a button on
    // the press edge, so without this held frame the click has no visible answer.
    uint16_t pending_button_ = NO_PENDING_BUTTON_;
    uint16_t press_ms_ = 0;
    size_t skin_;
    uint8_t ear_ = 0;
    size_t face_;
    size_t hair_;
    size_t top_;
    size_t bot_;
    size_t shoe_;
    size_t weapon_;
    Text facename_;
    Text eyecolorname_;
    std::array<Text, 9> rowlabels_;
    Text hairname_;
    Text bodyname_;
    Text earpair_;
    Text topname_;
    Text shoename_;
    Text wepname_;
    Text version_;

    static BoolPair<std::vector<int32_t>> available_faces_;
    static BoolPair<std::vector<int32_t>> available_hairs_;
};
}  // namespace ms