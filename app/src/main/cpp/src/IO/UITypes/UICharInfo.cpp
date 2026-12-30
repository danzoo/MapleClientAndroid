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
#include "UICharInfo.h"

#include <algorithm>
#include <imgwz/wz.hpp>

#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Graphics/GraphicsGL.h"
#include "../../Net/Packets/GameplayPackets.h"
#include "../../Net/Packets/PlayerInteractionPackets.h"
#include "../Components/MapleButton.h"
#include "../Components/TwoSpriteButton.h"
#include "../UI.h"
#include "UINotice.h"

namespace ms {
namespace {
// The panel background draws its own row plates: the 33x33 icon wells stand at x=11, tops at
// y=26/68/110 (42px pitch). Each text field has a name band above a dashed line at row+16 and
// a baked "ReqLv" label at x=49..70, y=row+20..30, so the level digits start right of it.
constexpr int16_t ITEM_ROW_PITCH = 42;
constexpr int16_t ITEM_VISIBLE_ROWS = 3;
constexpr int16_t ITEM_ICON_X = 12;
// Icon shifts the WZ origin 32px down, which turns the draw anchor into the TOP-left of the
// 32px cell (ink lands at 32-origin.y inside it). 26 is the well's own top: cell = well.
constexpr int16_t ITEM_ICON_Y = 26;
// Icons sit 2px below the cell top; text and hit boxes stay anchored to the row plate.
constexpr int16_t ITEM_ICON_DY = 2;
constexpr int16_t ITEM_NAME_X = 52;
constexpr int16_t ITEM_NAME_DY = -2;
constexpr int16_t ITEM_LV_X = 85;
constexpr int16_t ITEM_LV_DY = 15;
constexpr uint16_t ITEM_NAME_W = 94;
constexpr uint16_t ITEM_LV_W = 72;

constexpr int16_t PET_SPRITE_X = 59;
constexpr int16_t PET_SPRITE_Y = 120;
// Name plate painted into pet/backgrnd3 at the bottom of the pet well.
constexpr int16_t PET_NAME_X = 58;
constexpr int16_t PET_NAME_Y = 125;
constexpr int16_t PET_NAME_H = 19;
constexpr uint16_t PET_NAME_W = 92;
constexpr int16_t PET_ROW_Y = 30;
constexpr int16_t PET_ROW_PITCH = 42;
constexpr int16_t PET_EQUIP_X = 111;
constexpr int16_t PET_EQUIP_NAME_X = 152;
constexpr int16_t PET_EQUIP_REQLV_X = 183;
constexpr int16_t PET_EQUIP_NAME_BOX_Y = 0;
constexpr int16_t PET_EQUIP_NAME_BOX_H = 16;
constexpr int16_t PET_EQUIP_REQLV_BOX_Y = 20;
constexpr int16_t PET_EQUIP_REQLV_BOX_H = 10;
constexpr uint16_t PET_EQUIP_NAME_W = 92;
constexpr uint16_t PET_EQUIP_REQLV_W = 53;
// Value wells of pet/backgrnd2, in panel space: the left column spans (49,138) and the right one
// (180,204); both rows are 14px tall.
constexpr int16_t PET_VALUE_X1 = 51;
constexpr int16_t PET_VALUE_X2 = 182;
constexpr int16_t PET_VALUE_Y1 = 152;
constexpr int16_t PET_VALUE_Y2 = 170;
constexpr int16_t PET_VALUE_BOX_H = 14;
constexpr uint16_t PET_VALUE_W1 = 86;
constexpr uint16_t PET_VALUE_W2 = 21;

// Centres text ink inside a panel box. The glyph box reported by ink_vertical() includes the
// raster's 1px transparent pad on each side, so padding it this way lands the painted ink mid-box.
int16_t centered_text_y(const Text &text, int16_t top, int16_t height) {
    const Text::VerticalInk ink = text.ink_vertical();
    const int16_t ink_height = ink.bottom - ink.top;

    if (ink_height <= 0) {
        return top;
    }

    return static_cast<int16_t>(top + (height - ink_height) / 2 - ink.top);
}

constexpr int16_t EXC_LIST_X1 = 6;
constexpr int16_t EXC_LIST_Y1 = 23;
constexpr int16_t EXC_LIST_X2 = 164;
constexpr int16_t EXC_LIST_Y2 = 126;
constexpr int16_t EXC_GRID_X = 12;
constexpr int16_t EXC_GRID_Y = 26;
constexpr int16_t EXC_CELL = 32;
constexpr int16_t EXC_PITCH_X = 38;
constexpr int16_t EXC_PITCH_Y = 33;
constexpr int EXC_COLUMNS = 4;
constexpr int EXC_MAX = 12;
constexpr int32_t EXC_MESOS = 2147483647;

// The canonical top-to-bottom order of the pieces the item panel lists. This is the single
// source of truth for both the rows and the equip snapshot in update(): a slot that is not
// here (the look's placeholder TOP_DEFAULT / BOTTOM_DEFAULT, RING2, POCKET, ...) must never
// be compared, or the snapshot would differ every frame and rebuild the list endlessly.
constexpr EquipSlot::Id ITEM_SLOT_ORDER[] = {
    EquipSlot::Id::HAT,     EquipSlot::Id::FACE,
    EquipSlot::Id::EYE_ACC, EquipSlot::Id::EARACC,
    EquipSlot::Id::TOP,     EquipSlot::Id::BOTTOM,
    EquipSlot::Id::SHOES,   EquipSlot::Id::GLOVES,
    EquipSlot::Id::CAPE,    EquipSlot::Id::WEAPON,
    EquipSlot::Id::SHIELD,  EquipSlot::Id::RING1,
    EquipSlot::Id::PENDANT1, EquipSlot::Id::BELT,
    EquipSlot::Id::MEDAL
};

auto fn_char_info_request = []<typename... T>(T && ...args) {
    CharInfoRequestPacket(std::forward<T>(args)...).dispatch();
};
auto fn_trade_request = [](auto cid) {
    PlayerInteractionPacket(PlayerInteractionPacket::mode::CREATE,
                            PlayerInteractionPacket::CreateType::TRADE)
        .dispatch();
    PlayerInteractionPacket(PlayerInteractionPacket::mode::INVITE, cid)
        .dispatch();
};
auto fn_give_fame = []<typename... T>(T && ...args) {
    GiveFamePacket(std::forward<T>(args)...).dispatch();
};
}  // namespace

UICharInfo::UICharInfo(int32_t cid) :
    UIDragElement<PosCHARINFO>(),
    cid_(cid),
    personality_enabled_(false),
    collect_enabled_(false),
    damage_enabled_(false),
    item_enabled_(false),
    item_scroll_row_(0),
    pet_enabled_(false),
    pet_available_(false),
    pet_tab_(0),
    pet_stand_item_(0),
    pet_exception_enabled_(false),
    pet_exception_selected_(-1) {
    img::node close = img::wz::ui["Basic.img"]["BtClose3"];
    img::node UserInfo = img::wz::ui["UIWindow2.img"]["UserInfo"];
    img::node character = UserInfo["character"];
    img::node backgrnd = character["backgrnd"];

    /// Main Window
    sprites_.emplace_back(backgrnd);
    sprites_.emplace_back(character["backgrnd2"]);
    sprites_.emplace_back(character["name"]);

    Point<int16_t> backgrnd_dim = Texture(backgrnd).get_dimensions();
    Point<int16_t> close_dimensions = Point<int16_t>(backgrnd_dim.x() - 21, 6);

    buttons_[Buttons::BT_CLOSE] =
        std::make_unique<MapleButton>(close, close_dimensions);
    buttons_[Buttons::BT_COLLECT] =
        std::make_unique<MapleButton>(character["BtCollect"]);
    buttons_[Buttons::BT_DAMAGE] =
        std::make_unique<MapleButton>(character["BtDamage"]);
    buttons_[Buttons::BT_FAMILY] =
        std::make_unique<MapleButton>(character["BtFamily"]);
    buttons_[Buttons::BT_ITEM] =
        std::make_unique<MapleButton>(character["BtItem"]);
    buttons_[Buttons::BT_PARTY] =
        std::make_unique<MapleButton>(character["BtParty"]);
    buttons_[Buttons::BT_PERSONALITY] =
        std::make_unique<MapleButton>(character["BtPersonality"]);
    buttons_[Buttons::BT_PET] =
        std::make_unique<MapleButton>(character["BtPet"]);
    buttons_[Buttons::BT_POP_DOWN] =
        std::make_unique<MapleButton>(character["BtPopDown"]);
    buttons_[Buttons::BT_POP_UP] =
        std::make_unique<MapleButton>(character["BtPopUp"]);
    buttons_[Buttons::BT_RIDE] =
        std::make_unique<MapleButton>(character["BtRide"]);
    buttons_[Buttons::BT_TRADE] =
        std::make_unique<MapleButton>(character["BtTrad"]);

    name_ = Text(Text::Font::A12M, Text::Alignment::CENTER, Color::Name::WHITE);
    job_ = Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::EMPEROR);
    level_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::EMPEROR);
    fame_ = Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::EMPEROR);
    guild_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::EMPEROR);
    alliance_ =
        Text(Text::Font::A11M, Text::Alignment::LEFT, Color::Name::EMPEROR);

    // TODO: Check if player has a mount or pet, disable if they don't
    buttons_[Buttons::BT_PET]->set_state(Button::State::DISABLED);
    buttons_[Buttons::BT_RIDE]->set_state(Button::State::DISABLED);

#pragma region BottomWindow
    bottom_window_adj_ = Point<int16_t>(0, backgrnd_dim.y() + 1);

    /// Personality
    img::node personality = UserInfo["personality"];
    img::node personality_backgrnd = personality["backgrnd"];

    personality_sprites_.emplace_back(personality_backgrnd, bottom_window_adj_);
    personality_sprites_.emplace_back(personality["backgrnd2"],
                                      bottom_window_adj_);

    personality_sprites_enabled_[true].emplace_back(personality["backgrnd3"],
                                                    bottom_window_adj_);
    personality_sprites_enabled_[true].emplace_back(personality["backgrnd4"],
                                                    bottom_window_adj_);
    personality_sprites_enabled_[true].emplace_back(personality["center"],
                                                    bottom_window_adj_);
    personality_sprites_enabled_[false].emplace_back(
        personality["before30level"],
        bottom_window_adj_);

    personality_dimensions_ = Texture(personality_backgrnd).get_dimensions();

    /// Collect
    img::node collect = UserInfo["collect"];
    img::node collect_backgrnd = collect["backgrnd"];

    collect_sprites_.emplace_back(collect_backgrnd, bottom_window_adj_);
    collect_sprites_.emplace_back(collect["backgrnd2"], bottom_window_adj_);

    default_medal_ = collect["icon1"];

    buttons_[Buttons::BT_ARRAY_GET] =
        std::make_unique<MapleButton>(collect["BtArrayGet"],
                                      bottom_window_adj_);
    buttons_[Buttons::BT_ARRAY_NAME] =
        std::make_unique<MapleButton>(collect["BtArrayName"],
                                      bottom_window_adj_);

    medal_text_ = Text(Text::Font::A11M,
                       Text::Alignment::LEFT,
                       Color::Name::EMPEROR,
                       "Junior Adventurer");
    medal_total_ = Text(Text::Font::A11M,
                        Text::Alignment::LEFT,
                        Color::Name::EMPEROR,
                        "2");

    collect_dimensions_ = Texture(collect_backgrnd).get_dimensions();

    /// Damage
    img::node damage = UserInfo["damage"];
    img::node damage_backgrnd = damage["backgrnd"];

    damage_sprites_.emplace_back(damage_backgrnd, bottom_window_adj_);
    damage_sprites_.emplace_back(damage["backgrnd2"], bottom_window_adj_);
    damage_sprites_.emplace_back(damage["backgrnd3"], bottom_window_adj_);

    buttons_[Buttons::BT_FAQ] =
        std::make_unique<MapleButton>(damage["BtFAQ"], bottom_window_adj_);
    buttons_[Buttons::BT_REGIST] =
        std::make_unique<MapleButton>(damage["BtRegist"], bottom_window_adj_);

    damage_dimensions_ = Texture(damage_backgrnd).get_dimensions();
#pragma endregion

#pragma region Pet
    img::node pet = UserInfo["pet"];
    img::node pet_backgrnd = pet["backgrnd"];

    pet_sprites_.emplace_back(pet_backgrnd, bottom_window_adj_);
    pet_sprites_.emplace_back(pet["backgrnd2"], bottom_window_adj_);
    pet_sprites_.emplace_back(pet["backgrnd3"], bottom_window_adj_);
    pet_dimensions_ = Texture(pet_backgrnd).get_dimensions();

    for (int i = 0; i < 3; i++) {
        uint16_t tabid = static_cast<uint16_t>(Buttons::BT_PET_TAB0 + i);
        buttons_[tabid] = std::make_unique<TwoSpriteButton>(
            pet["Tab"]["disabled"][i],
            pet["Tab"]["enabled"][i],
            bottom_window_adj_);
        buttons_[tabid]->set_active(false);
        buttons_[tabid]->set_state(Button::State::DISABLED);
    }

    buttons_[Buttons::BT_PET_EXCEPTION] =
        std::make_unique<MapleButton>(pet["BtException"], bottom_window_adj_);
    buttons_[Buttons::BT_PET_EXCEPTION]->set_active(false);
    buttons_[Buttons::BT_PET_EXCEPTION]->set_state(Button::State::DISABLED);

    pet_name_ = Text(Text::Font::A11M,
                     Text::Alignment::CENTER,
                     Color::Name::WHITE,
                     "",
                     PET_NAME_W);
    pet_type_ = Text(Text::Font::A11M,
                     Text::Alignment::LEFT,
                     Color::Name::BLACK,
                     "",
                     PET_VALUE_W1);
    pet_level_ = Text(Text::Font::A11M,
                      Text::Alignment::LEFT,
                      Color::Name::BLACK,
                      "",
                      PET_VALUE_W2);
    pet_exp_ = Text(Text::Font::A11M,
                    Text::Alignment::LEFT,
                    Color::Name::BLACK,
                    "",
                    PET_VALUE_W1);
    pet_fullness_ = Text(Text::Font::A11M,
                         Text::Alignment::LEFT,
                         Color::Name::BLACK,
                         "",
                         PET_VALUE_W2);

    for (int row = 0; row < 3; row++) {
        pet_equip_names_[row] = Text(Text::Font::A11M,
                                     Text::Alignment::LEFT,
                                     Color::Name::EMPEROR,
                                     "",
                                     PET_EQUIP_NAME_W);
        pet_equip_reqlvs_[row] = Text(Text::Font::A11M,
                                      Text::Alignment::LEFT,
                                      Color::Name::DARKGREY,
                                      "",
                                      PET_EQUIP_REQLV_W);
        pet_equip_ids_[row] = 0;
    }

    /// Pet exception list
    img::node exception = UserInfo["exception"];
    img::node exception_backgrnd = exception["backgrnd"];

    pet_exception_adj_ =
        bottom_window_adj_ + Point<int16_t>(pet_dimensions_.x(), 0);
    pet_exception_sprites_.emplace_back(exception_backgrnd,
                                        pet_exception_adj_);
    pet_exception_sprites_.emplace_back(exception["backgrnd2"],
                                        pet_exception_adj_);
    pet_exception_dimensions_ =
        Texture(exception_backgrnd).get_dimensions();

    buttons_[Buttons::BT_PET_EXC_DELETE] =
        std::make_unique<MapleButton>(exception["BtDelete"],
                                      pet_exception_adj_);
    buttons_[Buttons::BT_PET_EXC_MESO] =
        std::make_unique<MapleButton>(exception["BtMeso"],
                                      pet_exception_adj_);
    buttons_[Buttons::BT_PET_EXC_ADD] =
        std::make_unique<MapleButton>(exception["BtRegist"],
                                      pet_exception_adj_);

    for (uint16_t id :
         { Buttons::BT_PET_EXC_DELETE, Buttons::BT_PET_EXC_MESO,
           Buttons::BT_PET_EXC_ADD }) {
        buttons_[id]->set_active(false);
        buttons_[id]->set_state(Button::State::DISABLED);
    }

    pet_exception_meso_ = Text(Text::Font::A11M,
                               Text::Alignment::CENTER,
                               Color::Name::BLACK,
                               "M",
                               EXC_CELL);
#pragma endregion

#pragma region RightWindow
    right_window_adj_ = Point<int16_t>(backgrnd_dim.x(), 0);

    /// Item
    img::node item = UserInfo["item"];
    img::node item_backgrnd = item["backgrnd"];

    item_sprites_.emplace_back(item_backgrnd, right_window_adj_);
    item_sprites_.emplace_back(item["backgrnd2"], right_window_adj_);

    item_dimensions_ = Texture(item_backgrnd).get_dimensions();

    // The item panel's own background already carries the row plates, so no borrowed slot art is
    // drawn: each worn piece is just its 32x32 icon centred in the row's plate, with the piece's
    // name and required level lettered to its right. The rows stand on the inventory's 41px pitch
    // inside the 159x127 inner background at (6, 23); the strip at the right edge slides them.
    item_scroll_row_ = 0;

    // One row here is one worn piece. The strip spans the inner background: top arrow on the
    // first row, bottom arrow ending on its last (137 + 13 = 150, the inner edge). The row count
    // is set in load_equips(), once the pieces he actually wears are known.
    item_slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                          Range<int16_t>(26, 135),
                          152,
                          ITEM_VISIBLE_ROWS,
                          ITEM_VISIBLE_ROWS,
                          [this](bool upwards) {
                              int16_t next = item_scroll_row_ + (upwards ? -1 : 1);
                              int16_t last = static_cast<int16_t>(
                                  item_rows_.size() - ITEM_VISIBLE_ROWS);
                              if (next >= 0 && next <= last) {
                                  clear_item_tooltip();
                                  item_scroll_row_ = next;
                              }
                          });
#pragma endregion

    dimension_ = backgrnd_dim;
    drag_area_ = Point<int16_t>(dimension_.x(), 20);

    // With no recorded position the card opens flush with the top of the screen, centred
    // horizontally; a position saved by dragging is used as it is.
    if (Setting<PosCHARINFO>::get().is_default()) {
        position_ = Point<int16_t>(
            (Constants::Constants::get().get_ui_viewwidth() - dimension_.x()) / 2,
            0);
    }

    target_character_ = &Stage::get().get_character(cid)->get();

    load_equips();
    refresh_pets();

    // Open with the pet panel already unfolded when this character has a pet to show.
    if (pet_available_ && is_self()) {
        pet_enabled_ = true;
        update_pet_buttons();
    }

    fn_char_info_request(cid);
}

void UICharInfo::draw(float inter) const {
    UIElement::draw_sprites(inter);

    for (size_t i = 0; i < Buttons::BT_ARRAY_GET; i++) {
        if (auto *const button = buttons_.at(i).get()) {
            button->draw(position_);
        }
    }

    /// Main Window
    int16_t row_height = 18;
    Point<int16_t> text_pos = position_ + Point<int16_t>(153, 65);

    // Feet rest higher in the display well (the plate's centre sits above the name band);
    // the avatar reads the character's live look, so an equipment change shows right away.
    target_character_->draw_preview(position_ + Point<int16_t>(58, 128), inter);

    name_.draw(position_ + Point<int16_t>(59, 130));
    level_.draw(text_pos + Point<int16_t>(0, row_height * 0 - 1));
    job_.draw(text_pos + Point<int16_t>(0, row_height * 1 - 1));
    fame_.draw(text_pos + Point<int16_t>(0, row_height * 2 - 1));
    guild_.draw(text_pos + Point<int16_t>(0, row_height * 3));
    alliance_.draw(text_pos + Point<int16_t>(0, row_height * 4));

    /// Personality
    if (personality_enabled_) {
        for (const Sprite &sprite : personality_sprites_) {
            sprite.draw(position_, inter);
        }

        bool show_personality = (target_character_->get_level() >= 30);

        for (const Sprite &sprite :
             personality_sprites_enabled_[show_personality]) {
            sprite.draw(position_, inter);
        }
    }

    /// Collect
    if (collect_enabled_) {
        for (const Sprite &sprite : collect_sprites_) {
            sprite.draw(position_, inter);
        }

        for (size_t i = 0; i < 15; i++) {
            div_t div = std::div(i, 5);
            default_medal_.draw(
                position_ + bottom_window_adj_ + Point<int16_t>(61, 66)
                    + Point<int16_t>(38 * div.rem, 38 * div.quot),
                inter);
        }

        for (size_t i = Buttons::BT_ARRAY_GET; i < Buttons::BT_FAQ; i++) {
            if (auto *const button = buttons_.at(i).get()) {
                button->draw(position_);
            }
        }

        Point<int16_t> text_pos = Point<int16_t>(121, 8);

        medal_text_.draw(position_ + bottom_window_adj_ + text_pos);
        medal_total_.draw(position_ + bottom_window_adj_ + text_pos
                          + Point<int16_t>(0, 19));
    }

    /// Damage
    if (damage_enabled_) {
        for (const Sprite &sprite : damage_sprites_) {
            sprite.draw(position_, inter);
        }

        for (size_t i = Buttons::BT_FAQ; i <= Buttons::BT_REGIST; i++) {
            if (auto *const button = buttons_.at(i).get()) {
                button->draw(position_);
            }
        }
    }

    /// Item
    if (item_enabled_) {
        for (const Sprite &sprite : item_sprites_) {
            sprite.draw(position_, inter);
        }

        for (int16_t row = 0; row < ITEM_VISIBLE_ROWS; row++) {
            size_t index = static_cast<size_t>(item_scroll_row_ + row);
            if (index >= item_rows_.size()) {
                break;
            }

            EquipSlot::Id slot = item_rows_[index];
            Point<int16_t> rowpos = position_ + item_row_pos(row);

            const auto &icon = item_icons_[slot];
            if (icon && icon->get_texture().is_valid()) {
                icon->draw(rowpos + Point<int16_t>(0, ITEM_ICON_DY));
            }

            // Name in the band above the dashed line; level digits beside the plate's own
            // baked "ReqLv" label below it. Offsets are from the cell top (= the anchor).
            item_names_[slot].draw(DrawArgument(
                rowpos + Point<int16_t>(ITEM_NAME_X - ITEM_ICON_X,
                                        ITEM_NAME_DY)));
            item_reqlvs_[slot].draw(DrawArgument(
                rowpos + Point<int16_t>(ITEM_LV_X - ITEM_ICON_X,
                                        ITEM_LV_DY)));
        }

        item_slider_.draw(position_ + right_window_adj_);
    }

    /// Pet
    if (pet_enabled_) {
        draw_pet_panel(inter);
    }

    if (pet_exception_enabled_) {
        draw_pet_exception_panel(inter);
    }
}

void UICharInfo::update() {
    // The worn-pieces list mirrors what the character wears on the map. Rebuild it when the
    // look changes so equipping or unequipping shows without closing and reopening the card.
    if (target_character_) {
        // While the map character climbs, the card shows an idle stand breathing on its
        // own clock; tick it here (a no-op in every other stance).
        target_character_->update_preview();

        bool changed = false;
        const CharEquips &equips = target_character_->get_look().get_equips();
        for (EquipSlot::Id slot : ITEM_SLOT_ORDER) {
            if (equip_snapshot_[slot] != equips.get_equip(slot)) {
                changed = true;
                break;
            }
        }
        if (changed) {
            clear_item_tooltip();
            load_equips();
        }
    }

    refresh_pets();

    if (pet_enabled_ && pet_stand_item_ != 0) {
        pet_stand_.update();
    }
}

Button::State UICharInfo::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_CLOSE:
            clear_item_tooltip();
            deactivate();
            return Button::State::NORMAL;
        case Buttons::BT_FAMILY: break;
        case Buttons::BT_PARTY:
            if (target_character_) {
                InviteToPartyPacket(target_character_->get_name()).dispatch();
            }
            return Button::State::NORMAL;
        case Buttons::BT_ITEM:
            show_right_window(buttonid);
            return Button::State::NORMAL;
        case Buttons::BT_COLLECT:
        case Buttons::BT_PERSONALITY:
        case Buttons::BT_RIDE:
        case Buttons::BT_PET:
        case Buttons::BT_DAMAGE:
            show_bottom_window(buttonid);
            return Button::State::NORMAL;
        case Buttons::BT_PET_TAB0:
        case Buttons::BT_PET_TAB1:
        case Buttons::BT_PET_TAB2:
            select_pet_tab(buttonid - Buttons::BT_PET_TAB0);
            return Button::State::IDENTITY;
        case Buttons::BT_PET_EXCEPTION:
            if (pet_enabled_ && selected_pet_look()) {
                pet_exception_enabled_ = !pet_exception_enabled_;
                pet_exception_selected_ = -1;
                clear_item_tooltip();
                update_pet_buttons();
            }
            return Button::State::IDENTITY;
        case Buttons::BT_PET_EXC_DELETE:
            remove_selected_excluded();
            return Button::State::IDENTITY;
        case Buttons::BT_PET_EXC_MESO:
            toggle_mesos_excluded();
            return Button::State::IDENTITY;
        case Buttons::BT_PET_EXC_ADD:
            prompt_add_excluded();
            return Button::State::IDENTITY;
        case Buttons::BT_POP_DOWN:
            fn_give_fame(target_character_->get_oid(),
                         GiveFamePacket::mode::DECREASE);
            break;
        case Buttons::BT_POP_UP:
            fn_give_fame(target_character_->get_oid(),
                         GiveFamePacket::mode::INCREASE);
            break;
        case Buttons::BT_TRADE: fn_trade_request(cid_); break;
        default: break;
    }

    return Button::State::DISABLED;
}

bool UICharInfo::is_in_range(Point<int16_t> cursorpos) const {
    Rectangle<int16_t> bounds =
        Rectangle<int16_t>(position_, position_ + dimension_);
    bool in_range = bounds.contains(cursorpos);

    if (personality_enabled_) {
        Rectangle<int16_t> panel =
            Rectangle<int16_t>(position_, position_ + personality_dimensions_);
        panel.shift(bottom_window_adj_);
        in_range = in_range || panel.contains(cursorpos);
    }

    if (collect_enabled_) {
        Rectangle<int16_t> panel =
            Rectangle<int16_t>(position_, position_ + collect_dimensions_);
        panel.shift(bottom_window_adj_);
        in_range = in_range || panel.contains(cursorpos);
    }

    if (damage_enabled_) {
        Rectangle<int16_t> panel =
            Rectangle<int16_t>(position_, position_ + damage_dimensions_);
        panel.shift(bottom_window_adj_);
        in_range = in_range || panel.contains(cursorpos);
    }

    if (item_enabled_) {
        Rectangle<int16_t> panel =
            Rectangle<int16_t>(position_, position_ + item_dimensions_);
        panel.shift(right_window_adj_);
        in_range = in_range || panel.contains(cursorpos);
    }

    if (pet_enabled_) {
        Rectangle<int16_t> panel =
            Rectangle<int16_t>(position_ + bottom_window_adj_,
                               position_ + bottom_window_adj_
                                   + pet_dimensions_);
        in_range = in_range || panel.contains(cursorpos);
    }

    if (pet_exception_enabled_) {
        Rectangle<int16_t> panel =
            Rectangle<int16_t>(position_ + pet_exception_adj_,
                               position_ + pet_exception_adj_
                                   + pet_exception_dimensions_);
        in_range = in_range || panel.contains(cursorpos);
    }

    return in_range;
}

void UICharInfo::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed && escape) {
        clear_item_tooltip();
        deactivate();
    }
}

UIElement::Type UICharInfo::get_type() const {
    return TYPE;
}

bool UICharInfo::is_for(int32_t cid) const {
    return cid_ == cid;
}

void UICharInfo::open_pet_exception() {
    if (!is_self()) {
        return;
    }

    makeactive();
    refresh_pets();

    if (!pet_available_) {
        return;
    }

    if (!pet_enabled_) {
        show_bottom_window(Buttons::BT_PET);
    }

    if (!pet_enabled_) {
        return;
    }

    bool selected_summoned = false;

    for (int i = 0; i < 3; i++) {
        if (pet_views_[i].item_id != 0 && pet_views_[i].summoned) {
            if (pet_tab_ != i) {
                pet_tab_ = i;
                rebuild_pet_display();
            }
            selected_summoned = true;
            break;
        }
    }

    if (!selected_summoned) {
        update_pet_buttons();
        return;
    }

    pet_exception_enabled_ = true;
    pet_exception_selected_ = -1;
    clear_item_tooltip();
    update_pet_buttons();
}

void UICharInfo::update_stats(int32_t character_id,
                              int16_t job_id,
                              uint8_t lv,
                              int16_t f,
                              const std::string &g,
                              const std::string &a) {
    cid_ = character_id;
    int32_t player_id = Stage::get().get_player().get_oid();

    auto bt_state = character_id == player_id ? Button::State::DISABLED
                                              : Button::State::NORMAL;

    buttons_[Buttons::BT_PARTY]->set_state(bt_state);
    buttons_[Buttons::BT_TRADE]->set_state(bt_state);
    buttons_[Buttons::BT_POP_DOWN]->set_state(bt_state);
    buttons_[Buttons::BT_POP_UP]->set_state(bt_state);

    Job character_job = Job(job_id);

    target_character_ = &Stage::get().get_character(character_id)->get();
    name_.change_text(target_character_->get_name());
    job_.change_text(character_job.get_name());
    level_.change_text(std::to_string(lv));
    fame_.change_text(std::to_string(f));
    guild_.change_text((g.empty() ? "-" : g));
    alliance_.change_text(a);

    clear_item_tooltip();
    load_equips();
    refresh_pets();
}

void UICharInfo::show_bottom_window(uint16_t buttonid) {
    bool was_personality_enabled = personality_enabled_;
    bool was_collect_enabled = collect_enabled_;
    bool was_damage_enabled = damage_enabled_;
    bool was_pet_enabled = pet_enabled_;
    personality_enabled_ = false;
    collect_enabled_ = false;
    damage_enabled_ = false;
    pet_enabled_ = false;

    switch (buttonid) {
        case Buttons::BT_PERSONALITY:
            personality_enabled_ = !was_personality_enabled;
            break;
        case Buttons::BT_COLLECT:
            collect_enabled_ = !was_collect_enabled;
            break;
        case Buttons::BT_DAMAGE: damage_enabled_ = !was_damage_enabled; break;
        case Buttons::BT_PET:
            if (pet_available_ && is_self()) {
                pet_enabled_ = !was_pet_enabled;
            }
            break;
    }

    if (!pet_enabled_) {
        pet_exception_enabled_ = false;
        pet_exception_selected_ = -1;
    } else {
        rebuild_pet_display();
    }

    clear_item_tooltip();
    update_pet_buttons();
}

void UICharInfo::show_right_window(uint16_t buttonid) {
    bool was_item_enabled = item_enabled_;
    item_enabled_ = false;

    switch (buttonid) {
        case Buttons::BT_ITEM: item_enabled_ = !was_item_enabled; break;
    }

    if (!item_enabled_) {
        clear_item_tooltip();
    }
}

void UICharInfo::load_equips() {
    item_icons_.clear();
    item_names_.clear();
    item_reqlvs_.clear();
    item_rows_.clear();
    equip_snapshot_.clear();

    if (target_character_) {
        // What the target wears is what the character on the map wears: the look holds one visual
        // id per slot (cash coverings already resolved by the server), which is all this shows.
        const CharEquips &equips = target_character_->get_look().get_equips();

        // Snapshot exactly the slots update() compares (ITEM_SLOT_ORDER). The look also seeds
        // placeholder clothes in TOP_DEFAULT / BOTTOM_DEFAULT and can carry pieces in RING2,
        // POCKET, ...; those are not rows, so they must not be part of the comparison. Previously
        // the snapshot was cleared to 0 for them while the live look returned their ids, which
        // made update() think the look changed every frame. It rebuilt the list and reset
        // item_scroll_row_ to 0 on every tick, so a touch swipe could never move the column.
        for (EquipSlot::Id slot : ITEM_SLOT_ORDER) {
            int32_t item_id = equips.get_equip(slot);
            equip_snapshot_[slot] = item_id;

            // Placeholder clothes live in the separate TOP_DEFAULT / BOTTOM_DEFAULT
            // slots, which are not part of ITEM_SLOT_ORDER, so anything that comes
            // back for a listed slot is a piece the character actually wears.

            if (item_id > 0 && ItemData::get(item_id).is_valid()) {
                const ItemData &data = ItemData::get(item_id);
                // The raw icon: the panel's wells are flat, the drop-shadow variant is for
                // the bag's raised cells.
                item_icons_[slot] =
                    std::make_unique<Icon>(std::make_unique<Icon::NullType>(),
                                           data.get_icon(true),
                                           -1);
                item_names_[slot] = Text(Text::Font::A11M,
                                         Text::Alignment::LEFT,
                                         Color::Name::EMPEROR,
                                         data.get_name(),
                                         ITEM_NAME_W);
                // Digits only: the plate already carries the "ReqLv" label they follow.
                item_reqlvs_[slot] =
                    Text(Text::Font::A11M,
                         Text::Alignment::LEFT,
                         Color::Name::DARKGREY,
                         std::to_string(data.get_reqlevel()),
                         ITEM_LV_W);
                item_rows_.push_back(slot);
            }
        }
    }

    int16_t rows = static_cast<int16_t>(item_rows_.size());
    int16_t last_row = rows > ITEM_VISIBLE_ROWS
                           ? static_cast<int16_t>(rows - ITEM_VISIBLE_ROWS)
                           : 0;

    // A real equip change rebuilds the rows, but it must not yank the reader back to the top:
    // keep the row (clamped to the new end) and put the slider on exactly the same row.
    if (item_scroll_row_ < 0) {
        item_scroll_row_ = 0;
    } else if (item_scroll_row_ > last_row) {
        item_scroll_row_ = last_row;
    }

    item_slider_.setrows(item_scroll_row_, ITEM_VISIBLE_ROWS,
                         rows > ITEM_VISIBLE_ROWS ? rows : ITEM_VISIBLE_ROWS);
}

Point<int16_t> UICharInfo::item_row_pos(int16_t row) const {
    return right_window_adj_
           + Point<int16_t>(ITEM_ICON_X, ITEM_ICON_Y + ITEM_ROW_PITCH * row);
}

void UICharInfo::clear_item_tooltip() {
    UI::get().clear_tooltip(Tooltip::Parent::CHAR_INFO);
}

EquipSlot::Id UICharInfo::item_slot_at(Point<int16_t> cursorpos) const {
    if (!item_enabled_) {
        return EquipSlot::Id::NONE;
    }

    for (int16_t row = 0; row < ITEM_VISIBLE_ROWS; row++) {
        size_t index = static_cast<size_t>(item_scroll_row_ + row);
        if (index >= item_rows_.size()) {
            break;
        }

        Point<int16_t> pos = position_ + item_row_pos(row);
        // The row's plate: the icon well plus its text field, so a tap on the name reads
        // the same piece as a tap on the icon. The anchor is the cell's top-left.
        Rectangle<int16_t> cell =
            Rectangle<int16_t>(pos + Point<int16_t>(-1, 0),
                               pos + Point<int16_t>(137, 33));

        if (cell.contains(cursorpos)) {
            return item_rows_[index];
        }
    }

    return EquipSlot::Id::NONE;
}

Cursor::State UICharInfo::send_cursor(bool pressed, Point<int16_t> cursorpos) {
    Cursor::State dstate = UIDragElement::send_cursor(pressed, cursorpos);

    if (dragged_) {
        return dstate;
    }

    if (item_enabled_) {
        // The strip is asked in the same right-panel space it is drawn in, before the cells:
        // a press on the track scrolls the column instead of dragging the window.
        Cursor::State sstate = item_slider_.send_cursor(
            cursorpos - position_ - right_window_adj_, pressed);

        if (sstate != Cursor::State::IDLE) {
            clear_item_tooltip();
            return sstate;
        }
    }

    EquipSlot::Id slot = item_slot_at(cursorpos);

    if (slot != EquipSlot::Id::NONE && item_icons_[slot]
        && item_icons_[slot]->get_texture().is_valid()) {
        if (!pressed) {
            return Cursor::State::CAN_CLICK;
        }

        // Another character's piece is only ever read, never carried: the preview is built from
        // the item type's own numbers, because what was scrolled into his piece is not known here.
        const CharEquips &equips = target_character_->get_look().get_equips();
        int16_t row = 0;
        for (size_t i = item_scroll_row_; i < item_rows_.size(); i++) {
            if (item_rows_[i] == slot) {
                row = static_cast<int16_t>(i - item_scroll_row_);
                break;
            }
        }
        const Point<int16_t> centre = position_ + item_row_pos(row)
                                      + Point<int16_t>(16, 16 + ITEM_ICON_DY);

        UI::get().show_goods(Tooltip::Parent::CHAR_INFO,
                             equips.get_equip(slot),
                             centre);

        return Cursor::State::IDLE;
    }

    if (pet_enabled_) {
        int eq_row = pet_equip_row_at(cursorpos);
        if (eq_row >= 0 && pet_equip_ids_[eq_row] > 0) {
            if (!pressed) {
                return Cursor::State::CAN_CLICK;
            }

            const Point<int16_t> centre =
                position_ + bottom_window_adj_
                + Point<int16_t>(PET_EQUIP_X + 16,
                                 PET_ROW_Y + PET_ROW_PITCH * eq_row + 16);
            UI::get().show_equip(
                Tooltip::Parent::CHAR_INFO,
                static_cast<int16_t>(EquipSlot::Id::PET_EQUIP1 + eq_row),
                centre,
                InventoryType::Id::EQUIPPED);
            return Cursor::State::IDLE;
        }
    }

    if (pet_exception_enabled_ && selected_pet_look()) {
        int cell = pet_exception_cell_at(cursorpos);
        if (cell >= 0) {
            const auto &items =
                selected_pet_look()->get_excluded_items();
            if (cell < static_cast<int>(items.size())) {
                if (!pressed) {
                    return Cursor::State::CAN_CLICK;
                }

                pet_exception_selected_ = cell;
                clear_item_tooltip();

                int32_t item_id = items[cell];
                if (item_id != EXC_MESOS) {
                    const Point<int16_t> centre =
                        position_ + pet_exception_cell_origin(cell)
                        + Point<int16_t>(EXC_CELL / 2, EXC_CELL / 2);
                    UI::get().show_item(Tooltip::Parent::CHAR_INFO,
                                        item_id,
                                        centre);
                }

                update_pet_buttons();
                return Cursor::State::IDLE;
            }
        }
    }

    if ((pet_enabled_ || pet_exception_enabled_ || item_enabled_)
        && is_in_range(cursorpos)) {
        clear_item_tooltip();
    }

    return dstate;
}

bool UICharInfo::send_icon(const Icon &icon, Point<int16_t> cursorpos) {
    if (pet_exception_enabled_ && selected_pet_look()
        && pet_exception_list_contains(cursorpos)) {
        int32_t item_id = icon.get_item_id();
        const PetLook *look = selected_pet_look();
        std::vector<int32_t> items = look->get_excluded_items();

        if (item_id > 0 && static_cast<int>(items.size()) < EXC_MAX
            && std::find(items.begin(), items.end(), item_id) == items.end()) {
            items.push_back(item_id);
            send_exclusions(pet_views_[pet_tab_].unique_id, std::move(items));
        }
        return true;
    }

    if (pet_enabled_ && is_self()) {
        bool has_summoned = false;
        for (const PetView &view : pet_views_) {
            if (view.item_id != 0 && view.summoned) {
                has_summoned = true;
                break;
            }
        }

        const int32_t item_id = icon.get_item_id();
        Point<int16_t> local = cursorpos - position_ - bottom_window_adj_;
        const bool on_pet_panel = local.x() >= 0 && local.x() < pet_dimensions_.x()
                                  && local.y() >= 0 && local.y() < pet_dimensions_.y();

        if (has_summoned && on_pet_panel && item_id / 10000 == 212) {
            Inventory &inventory = Stage::get().get_player().get_inventory();
            const int16_t slot =
                inventory.find_item(InventoryType::Id::USE, item_id);
            if (slot > 0) {
                PetFoodPacket(slot, item_id).dispatch();
            }
        }
    }

    return true;
}

void UICharInfo::send_scroll(double yoffset) {
    // A swipe belongs to the column only while the finger is over the item panel; a swipe
    // over the card itself must not slide a list the finger is not on.
    if (!item_enabled_) {
        return;
    }

    Rectangle<int16_t> panel(
        position_ + right_window_adj_,
        position_ + right_window_adj_ + item_dimensions_);

    if (panel.contains(UI::get().get_cursor_position())) {
        item_slider_.send_scroll(yoffset);
    }
}

bool UICharInfo::is_self() const {
    return cid_ == Stage::get().get_player().get_oid();
}

PetLook *UICharInfo::find_pet_look(int64_t unique_id) {
    if (!is_self()) {
        return nullptr;
    }

    for (PetLook &look : Stage::get().get_player().get_pets()) {
        if (look.get_itemid() != 0
            && static_cast<int64_t>(look.get_uniqueid()) == unique_id) {
            return &look;
        }
    }

    return nullptr;
}

PetLook *UICharInfo::selected_pet_look() {
    if (!pet_enabled_ || pet_tab_ < 0 || pet_tab_ >= 3) {
        return nullptr;
    }

    const PetView &view = pet_views_[pet_tab_];
    if (view.item_id == 0) {
        return nullptr;
    }

    return find_pet_look(view.unique_id);
}

const PetLook *UICharInfo::selected_pet_look() const {
    return const_cast<UICharInfo *>(this)->selected_pet_look();
}

void UICharInfo::refresh_pets() {
    std::array<PetView, 3> views {};
    int count = 0;

    if (is_self() && target_character_) {
        const Inventory &inventory =
            Stage::get().get_player().get_inventory();
        int16_t slotmax =
            static_cast<int16_t>(inventory.get_slotmax(InventoryType::Id::CASH));

        for (int16_t slot = 1; slot <= slotmax && count < 3; ++slot) {
            auto pet = inventory.get_pet(InventoryType::Id::CASH, slot);
            if (!pet) {
                continue;
            }

            const Pet &data = pet->get();
            PetView &view = views[count];
            view.cash_slot = slot;
            view.item_id = data.get_item_id();
            view.unique_id = data.get_unique_id();
            view.name = data.get_name();
            view.level = data.get_level();
            view.closeness = data.get_closeness();
            view.fullness = data.get_fullness();

            for (const PetLook &look :
                 Stage::get().get_player().get_pets()) {
                if (look.get_itemid() == view.item_id
                    && static_cast<int64_t>(look.get_uniqueid())
                           == view.unique_id) {
                    view.summoned = true;
                    if (!look.get_name().empty()) {
                        view.name = look.get_name();
                    }
                    break;
                }
            }

            ++count;
        }
    }

    int old_tab = pet_tab_;
    int64_t old_uid = (old_tab >= 0 && old_tab < 3)
                          ? pet_views_[old_tab].unique_id
                          : 0;
    bool old_summoned = (old_tab >= 0 && old_tab < 3)
                            ? pet_views_[old_tab].summoned
                            : false;

    pet_views_ = std::move(views);
    pet_available_ = count > 0;

    if (!pet_available_) {
        pet_enabled_ = false;
        pet_tab_ = 0;
        pet_exception_enabled_ = false;
        pet_exception_selected_ = -1;
    } else if (pet_tab_ < 0 || pet_tab_ >= 3
               || pet_views_[pet_tab_].item_id == 0) {
        pet_tab_ = 0;
        for (int i = 0; i < 3; i++) {
            if (pet_views_[i].item_id != 0) {
                pet_tab_ = i;
                break;
            }
        }
        pet_exception_enabled_ = false;
        pet_exception_selected_ = -1;
        clear_item_tooltip();
    } else if (old_tab != pet_tab_
               || old_uid != pet_views_[pet_tab_].unique_id
               || old_summoned != pet_views_[pet_tab_].summoned) {
        pet_exception_enabled_ = false;
        pet_exception_selected_ = -1;
        clear_item_tooltip();
    }

    update_pet_equips();
    rebuild_pet_display();
    update_pet_buttons();
}

void UICharInfo::rebuild_pet_display() {
    if (!pet_available_ || pet_tab_ < 0 || pet_tab_ >= 3) {
        pet_stand_item_ = 0;
        pet_stand_ = Animation();
        pet_name_.change_text("");
        pet_type_.change_text("");
        pet_level_.change_text("");
        pet_exp_.change_text("");
        pet_fullness_.change_text("");
        return;
    }

    const PetView &view = pet_views_[pet_tab_];

    if (view.item_id > 0 && ItemData::get(view.item_id).is_valid()) {
        const ItemData &data = ItemData::get(view.item_id);
        pet_type_.change_text(data.get_name());
    } else {
        pet_type_.change_text("");
    }

    if (view.item_id > 0) {
        if (pet_stand_item_ != view.item_id) {
            pet_stand_item_ = view.item_id;
            const std::string strid = std::to_string(view.item_id);
            img::node stand = img::wz::item["Pet"][strid + ".img"]["stand0"];
            if (stand) {
                pet_stand_ = Animation(stand);
            } else {
                pet_stand_ = Animation();
            }
        }
    } else {
        pet_stand_item_ = 0;
        pet_stand_ = Animation();
    }

    pet_name_.change_text(view.name);
    pet_level_.change_text(std::to_string(view.level));
    pet_exp_.change_text(std::to_string(view.closeness));
    pet_fullness_.change_text(std::to_string(view.fullness));
}

void UICharInfo::update_pet_equips() {
    const bool self = is_self();
    const Inventory *inventory =
        self ? &Stage::get().get_player().get_inventory() : nullptr;

    for (int row = 0; row < 3; row++) {
        int32_t item_id = 0;
        if (inventory) {
            item_id = inventory->get_item_id(
                InventoryType::Id::EQUIPPED,
                static_cast<int16_t>(EquipSlot::Id::PET_EQUIP1 + row));
        }

        if (item_id == pet_equip_ids_[row]
            && (item_id == 0 || pet_equip_icons_[row])) {
            continue;
        }

        pet_equip_ids_[row] = item_id;

        if (item_id > 0 && ItemData::get(item_id).is_valid()) {
            const ItemData &data = ItemData::get(item_id);
            pet_equip_icons_[row] =
                std::make_unique<Icon>(std::make_unique<Icon::NullType>(),
                                       data.get_icon(false),
                                       -1);
            pet_equip_names_[row].change_text(data.get_name());
            pet_equip_reqlvs_[row].change_text(
                std::to_string(data.get_reqlevel()));
        } else {
            pet_equip_icons_[row].reset();
            pet_equip_names_[row].change_text("");
            pet_equip_reqlvs_[row].change_text("");
        }
    }
}

void UICharInfo::update_pet_buttons() {
    if (auto *button = buttons_[Buttons::BT_PET].get()) {
        button->set_state(pet_available_ && is_self()
                              ? Button::State::NORMAL
                              : Button::State::DISABLED);
    }

    const bool show_tabs = pet_enabled_ && pet_available_;
    for (int i = 0; i < 3; i++) {
        auto *tab = buttons_[static_cast<uint16_t>(Buttons::BT_PET_TAB0 + i)]
                        .get();
        if (!tab) {
            continue;
        }

        tab->set_active(show_tabs);
        if (!show_tabs || pet_views_[i].item_id == 0) {
            tab->set_state(Button::State::DISABLED);
        } else if (i == pet_tab_) {
            tab->set_state(Button::State::PRESSED);
        } else {
            tab->set_state(Button::State::NORMAL);
        }
    }

    const bool has_look = selected_pet_look() != nullptr;
    const bool show_exception_button = pet_enabled_;

    if (auto *button = buttons_[Buttons::BT_PET_EXCEPTION].get()) {
        button->set_active(show_exception_button);
        if (!show_exception_button || !has_look) {
            button->set_state(Button::State::DISABLED);
        } else {
            button->set_state(pet_exception_enabled_
                                  ? Button::State::SELECTED
                                  : Button::State::NORMAL);
        }
    }

    const bool exc_open = pet_exception_enabled_ && has_look;
    const PetLook *look = exc_open ? selected_pet_look() : nullptr;
    static const std::vector<int32_t> empty_items;
    const auto &items =
        look ? look->get_excluded_items() : empty_items;
    const int item_count = static_cast<int>(items.size());

    if (pet_exception_selected_ >= item_count) {
        pet_exception_selected_ = -1;
    }

    const bool has_meso =
        std::find(items.begin(), items.end(), EXC_MESOS) != items.end();
    const bool can_delete = look && pet_exception_selected_ >= 0
                            && pet_exception_selected_ < item_count;
    const bool can_add = look && item_count < EXC_MAX;

    auto *delete_button = buttons_[Buttons::BT_PET_EXC_DELETE].get();
    if (delete_button) {
        delete_button->set_active(exc_open);
        delete_button->set_state(exc_open && can_delete
                                     ? Button::State::NORMAL
                                     : Button::State::DISABLED);
    }

    auto *meso_button = buttons_[Buttons::BT_PET_EXC_MESO].get();
    if (meso_button) {
        meso_button->set_active(exc_open);
        if (!exc_open || (!has_meso && !can_add)) {
            meso_button->set_state(Button::State::DISABLED);
        } else {
            meso_button->set_state(has_meso ? Button::State::SELECTED
                                            : Button::State::NORMAL);
        }
    }

    auto *add_button = buttons_[Buttons::BT_PET_EXC_ADD].get();
    if (add_button) {
        add_button->set_active(exc_open);
        add_button->set_state(exc_open && can_add ? Button::State::NORMAL
                                                  : Button::State::DISABLED);
    }
}

void UICharInfo::select_pet_tab(int tab) {
    if (!pet_enabled_ || tab < 0 || tab >= 3 || tab == pet_tab_
        || pet_views_[tab].item_id == 0) {
        return;
    }

    pet_tab_ = tab;
    pet_exception_enabled_ = false;
    pet_exception_selected_ = -1;
    clear_item_tooltip();
    rebuild_pet_display();
    update_pet_buttons();
}

void UICharInfo::send_exclusions(int64_t unique_id,
                                 std::vector<int32_t> items) {
    if (static_cast<int>(items.size()) > EXC_MAX) {
        items.resize(EXC_MAX);
    }

    if (PetLook *look = find_pet_look(unique_id)) {
        look->set_excluded_items(items);
    }

    PetExcludeItemsPacket(static_cast<int32_t>(unique_id), items).dispatch();
    pet_exception_selected_ = -1;
    update_pet_buttons();
}

void UICharInfo::add_excluded_number(int64_t unique_id, int32_t number) {
    if (number <= 0) {
        return;
    }

    PetLook *look = find_pet_look(unique_id);
    if (!look) {
        return;
    }

    std::vector<int32_t> items = look->get_excluded_items();
    if (static_cast<int>(items.size()) >= EXC_MAX
        || std::find(items.begin(), items.end(), number) != items.end()) {
        return;
    }

    if (number != EXC_MESOS && !ItemData::get(number).is_valid()) {
        return;
    }

    items.push_back(number);
    send_exclusions(unique_id, std::move(items));
}

void UICharInfo::toggle_mesos_excluded() {
    if (!pet_exception_enabled_) {
        return;
    }

    PetLook *look = selected_pet_look();
    if (!look) {
        return;
    }

    std::vector<int32_t> items = look->get_excluded_items();
    auto iter = std::find(items.begin(), items.end(), EXC_MESOS);

    if (iter != items.end()) {
        items.erase(iter);
    } else {
        if (static_cast<int>(items.size()) >= EXC_MAX) {
            return;
        }
        items.push_back(EXC_MESOS);
    }

    send_exclusions(pet_views_[pet_tab_].unique_id, std::move(items));
}

void UICharInfo::remove_selected_excluded() {
    if (!pet_exception_enabled_) {
        return;
    }

    PetLook *look = selected_pet_look();
    if (!look) {
        return;
    }

    std::vector<int32_t> items = look->get_excluded_items();
    if (pet_exception_selected_ < 0
        || pet_exception_selected_ >= static_cast<int>(items.size())) {
        pet_exception_selected_ = -1;
        update_pet_buttons();
        return;
    }

    items.erase(items.begin() + pet_exception_selected_);
    send_exclusions(pet_views_[pet_tab_].unique_id, std::move(items));
}

void UICharInfo::prompt_add_excluded() {
    if (!pet_exception_enabled_) {
        return;
    }

    PetLook *look = selected_pet_look();
    if (!look
        || static_cast<int>(look->get_excluded_items().size()) >= EXC_MAX) {
        return;
    }

    const int64_t unique_id = pet_views_[pet_tab_].unique_id;
    auto callback = [unique_id](int32_t number) {
        if (auto element = UI::get().get_element<UICharInfo>()) {
            element->get().add_excluded_number(unique_id, number);
        }
    };

    UI::get().emplace<UIEnterNumber>("请输入要忽略的道具ID",
                                     callback,
                                     99999999,
                                     0);
}

int UICharInfo::pet_equip_row_at(Point<int16_t> cursorpos) const {
    Point<int16_t> local = cursorpos - position_ - bottom_window_adj_;

    for (int row = 0; row < 3; row++) {
        int16_t top = static_cast<int16_t>(PET_ROW_Y + PET_ROW_PITCH * row);
        if (local.x() >= PET_EQUIP_X && local.x() <= PET_EQUIP_X + 133
            && local.y() >= top && local.y() <= top + 32) {
            return row;
        }
    }

    return -1;
}

bool UICharInfo::pet_exception_list_contains(Point<int16_t> cursorpos) const {
    Point<int16_t> local = cursorpos - position_ - pet_exception_adj_;

    return local.x() >= EXC_LIST_X1 && local.x() <= EXC_LIST_X2
           && local.y() >= EXC_LIST_Y1 && local.y() <= EXC_LIST_Y2;
}

int UICharInfo::pet_exception_cell_at(Point<int16_t> cursorpos) const {
    const PetLook *look = selected_pet_look();
    if (!look) {
        return -1;
    }

    const int count = std::min(
        static_cast<int>(look->get_excluded_items().size()),
        EXC_MAX);
    Point<int16_t> local = cursorpos - position_ - pet_exception_adj_;

    for (int i = 0; i < count; i++) {
        int16_t x = static_cast<int16_t>(EXC_GRID_X
                                         + (i % EXC_COLUMNS) * EXC_PITCH_X);
        int16_t y = static_cast<int16_t>(EXC_GRID_Y
                                         + (i / EXC_COLUMNS) * EXC_PITCH_Y);
        if (local.x() >= x && local.x() < x + EXC_CELL && local.y() >= y
            && local.y() < y + EXC_CELL) {
            return i;
        }
    }

    return -1;
}

Point<int16_t> UICharInfo::pet_exception_cell_origin(int index) const {
    return pet_exception_adj_
           + Point<int16_t>(
               static_cast<int16_t>(EXC_GRID_X
                                    + (index % EXC_COLUMNS) * EXC_PITCH_X),
               static_cast<int16_t>(EXC_GRID_Y
                                    + (index / EXC_COLUMNS) * EXC_PITCH_Y));
}

void UICharInfo::draw_pet_panel(float inter) const {
    for (const Sprite &sprite : pet_sprites_) {
        sprite.draw(position_, inter);
    }

    Point<int16_t> origin = position_ + bottom_window_adj_;

    if (pet_tab_ < 0 || pet_tab_ >= 3) {
        return;
    }

    for (int i = 0; i < 3; i++) {
        if (auto *button =
                buttons_.at(static_cast<uint16_t>(Buttons::BT_PET_TAB0 + i))
                    .get()) {
            button->draw(position_);
        }
    }

    if (pet_stand_item_ != 0) {
        pet_stand_.draw(DrawArgument(origin
                                         + Point<int16_t>(PET_SPRITE_X,
                                                          PET_SPRITE_Y),
                                     true),
                        inter);
    }

    pet_name_.draw(origin
                   + Point<int16_t>(
                       PET_NAME_X,
                       centered_text_y(pet_name_, PET_NAME_Y, PET_NAME_H)));

    for (int row = 0; row < 3; row++) {
        Point<int16_t> rowpos =
            origin
            + Point<int16_t>(PET_EQUIP_X,
                             static_cast<int16_t>(PET_ROW_Y
                                                  + PET_ROW_PITCH * row));

        if (pet_equip_icons_[row]
            && pet_equip_icons_[row]->get_texture().is_valid()) {
            pet_equip_icons_[row]->draw(rowpos);
        }

        pet_equip_names_[row].draw(
            DrawArgument(rowpos
                         + Point<int16_t>(
                             PET_EQUIP_NAME_X - PET_EQUIP_X,
                             centered_text_y(pet_equip_names_[row],
                                             PET_EQUIP_NAME_BOX_Y,
                                             PET_EQUIP_NAME_BOX_H))));
        pet_equip_reqlvs_[row].draw(
            DrawArgument(rowpos
                         + Point<int16_t>(
                             PET_EQUIP_REQLV_X - PET_EQUIP_X,
                             centered_text_y(pet_equip_reqlvs_[row],
                                             PET_EQUIP_REQLV_BOX_Y,
                                             PET_EQUIP_REQLV_BOX_H)
                                 + 1)));
    }

    pet_type_.draw(
        origin
        + Point<int16_t>(PET_VALUE_X1,
                         centered_text_y(pet_type_, PET_VALUE_Y1,
                                         PET_VALUE_BOX_H)
                             + 1));
    pet_level_.draw(
        origin
        + Point<int16_t>(PET_VALUE_X2,
                         centered_text_y(pet_level_, PET_VALUE_Y1,
                                         PET_VALUE_BOX_H)
                             + 1));
    pet_exp_.draw(
        origin
        + Point<int16_t>(PET_VALUE_X1,
                         centered_text_y(pet_exp_, PET_VALUE_Y2,
                                         PET_VALUE_BOX_H)
                             + 1));
    pet_fullness_.draw(
        origin
        + Point<int16_t>(PET_VALUE_X2,
                         centered_text_y(pet_fullness_, PET_VALUE_Y2,
                                         PET_VALUE_BOX_H)
                             + 1));

    if (auto *button = buttons_.at(Buttons::BT_PET_EXCEPTION).get()) {
        button->draw(position_);
    }
}

void UICharInfo::draw_pet_exception_panel(float inter) const {
    for (const Sprite &sprite : pet_exception_sprites_) {
        sprite.draw(position_, inter);
    }

    const PetLook *look = selected_pet_look();
    if (look) {
        const auto &items = look->get_excluded_items();
        const int count =
            std::min(static_cast<int>(items.size()), EXC_MAX);

        for (int i = 0; i < count; i++) {
            Point<int16_t> cell =
                position_ + pet_exception_cell_origin(i);
            int32_t item_id = items[i];

            if (item_id == EXC_MESOS) {
                pet_exception_meso_.draw(cell + Point<int16_t>(0, 10));
            } else if (ItemData::get(item_id).is_valid()) {
                const Texture &texture = ItemData::get(item_id).get_icon(false);
                if (texture.is_valid()) {
                    texture.draw(DrawArgument(cell
                                              + Point<int16_t>(0, EXC_CELL)));
                }
            }

            if (i == pet_exception_selected_) {
                auto &gl = GraphicsGL::get();
                const float r = 1.0f;
                const float g = 0.65f;
                const float b = 0.0f;
                gl.draw_rectangle(cell.x(), cell.y(), EXC_CELL, 2, r, g, b,
                                  1.0f);
                gl.draw_rectangle(cell.x(), cell.y() + EXC_CELL - 2, EXC_CELL,
                                  2, r, g, b, 1.0f);
                gl.draw_rectangle(cell.x(), cell.y(), 2, EXC_CELL, r, g, b,
                                  1.0f);
                gl.draw_rectangle(cell.x() + EXC_CELL - 2, cell.y(), 2,
                                  EXC_CELL, r, g, b, 1.0f);
            }
        }
    }

    for (uint16_t id :
         { Buttons::BT_PET_EXC_DELETE, Buttons::BT_PET_EXC_MESO,
           Buttons::BT_PET_EXC_ADD }) {
        if (auto *button = buttons_.at(id).get()) {
            button->draw(position_);
        }
    }
}

bool UICharInfo::is_in_drag_range(Point<int16_t> cursorpos) const {
    // The open item panel never carries the window: a finger put down anywhere on it either
    // taps a piece or swipes the list (the touch layer commits a vertical swipe to send_scroll
    // before any hold). The window is carried by its own title strip only.
    auto bounds = Rectangle<int16_t>(position_, position_ + drag_area_);

    return bounds.contains(cursorpos);
}
}  // namespace ms