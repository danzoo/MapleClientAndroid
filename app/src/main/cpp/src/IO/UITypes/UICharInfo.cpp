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

#include <imgwz/wz.hpp>

#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/PlayerInteractionPackets.h"
#include "../Components/MapleButton.h"
#include "../UI.h"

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
constexpr int16_t ITEM_LV_DY = 16;
constexpr uint16_t ITEM_NAME_W = 94;
constexpr uint16_t ITEM_LV_W = 72;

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
    is_loading_(true),
    timestep_(Constants::TIMESTEP),
    personality_enabled_(false),
    collect_enabled_(false),
    damage_enabled_(false),
    item_enabled_(false),
    item_scroll_row_(0) {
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

    /// Farm
    img::node farm = UserInfo["farm"];
    img::node farm_backgrnd = farm["backgrnd"];

    loading_ = farm["loading"];

    farm_dim_ = Texture(farm_backgrnd).get_dimensions();
    farm_adj_ = Point<int16_t>(-farm_dim_.x(), 0);

    sprites_.emplace_back(farm_backgrnd, farm_adj_);
    sprites_.emplace_back(farm["backgrnd2"], farm_adj_);
    sprites_.emplace_back(farm["default"], farm_adj_);
    sprites_.emplace_back(farm["cover"], farm_adj_);

    buttons_[Buttons::BT_FRIEND] =
        std::make_unique<MapleButton>(farm["btFriend"], farm_adj_);
    buttons_[Buttons::BT_VISIT] =
        std::make_unique<MapleButton>(farm["btVisit"], farm_adj_);

    farm_name_ =
        Text(Text::Font::A11M, Text::Alignment::CENTER, Color::Name::SUPERNOVA);
    farm_level_ = Charset(farm["number"], Charset::Alignment::LEFT);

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

    target_character_ = &Stage::get().get_character(cid)->get();

    load_equips();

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

    name_.draw(position_ + Point<int16_t>(59, 131));
    level_.draw(text_pos + Point<int16_t>(0, row_height * 0));
    job_.draw(text_pos + Point<int16_t>(0, row_height * 1));
    fame_.draw(text_pos + Point<int16_t>(0, row_height * 2));
    guild_.draw(text_pos + Point<int16_t>(0, row_height * 3)
                + Point<int16_t>(0, 1));
    alliance_.draw(text_pos + Point<int16_t>(0, row_height * 4));

    /// Farm
    Point<int16_t> farm_pos = position_ + farm_adj_;

    if (is_loading_) {
        loading_.draw(farm_pos, inter);
    }

    farm_name_.draw(farm_pos + Point<int16_t>(136, 51));
    farm_level_.draw(farm_level_text_, farm_pos + Point<int16_t>(126, 34));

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

        for (size_t i = Buttons::BT_FAQ; i < buttons_.size(); i++) {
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
}

void UICharInfo::update() {
    // The spinner used to be held for two hundred and fifty five updates; that is two thousand and
    // forty milliseconds of the eight millisecond tick it was written against.
    // The spinner is held for Constants::CHAR_INFO_LOADING_MS before the fetched information is
    // shown, whatever the timestep counts that out in.
    if (timestep_ >= Constants::CHAR_INFO_LOADING_MS) {
        is_loading_ = false;
    } else {
        loading_.update();
        timestep_ += Constants::TIMESTEP;
    }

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
}

Button::State UICharInfo::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_CLOSE:
            clear_item_tooltip();
            deactivate();
            return Button::State::NORMAL;
        case Buttons::BT_FAMILY:
        case Buttons::BT_PARTY: break;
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
        case Buttons::BT_POP_DOWN:
            fn_give_fame(target_character_->get_oid(),
                         GiveFamePacket::mode::DECREASE);
            break;
        case Buttons::BT_POP_UP:
            fn_give_fame(target_character_->get_oid(),
                         GiveFamePacket::mode::INCREASE);
            break;
        case Buttons::BT_TRADE: fn_trade_request(cid_); break;
        case Buttons::BT_FRIEND:
        case Buttons::BT_VISIT:
        default: break;
    }

    return Button::State::DISABLED;
}

bool UICharInfo::is_in_range(Point<int16_t> cursorpos) const {
    Rectangle<int16_t> bounds =
        Rectangle<int16_t>(position_, position_ + dimension_);

    Rectangle<int16_t> farm_bounds =
        Rectangle<int16_t>(position_, position_ + farm_dim_);
    farm_bounds.shift(farm_adj_);

    Rectangle<int16_t> bottom_bounds =
        Rectangle<int16_t>(Point<int16_t>(0, 0), Point<int16_t>(0, 0));
    Rectangle<int16_t> right_bounds =
        Rectangle<int16_t>(Point<int16_t>(0, 0), Point<int16_t>(0, 0));

    if (personality_enabled_) {
        bottom_bounds =
            Rectangle<int16_t>(position_, position_ + personality_dimensions_);
        bottom_bounds.shift(bottom_window_adj_);
    }

    if (collect_enabled_) {
        bottom_bounds =
            Rectangle<int16_t>(position_, position_ + collect_dimensions_);
        bottom_bounds.shift(bottom_window_adj_);
    }

    if (damage_enabled_) {
        bottom_bounds =
            Rectangle<int16_t>(position_, position_ + damage_dimensions_);
        bottom_bounds.shift(bottom_window_adj_);
    }

    if (item_enabled_) {
        right_bounds =
            Rectangle<int16_t>(position_, position_ + item_dimensions_);
        right_bounds.shift(right_window_adj_);
    }

    return bounds.contains(cursorpos) || farm_bounds.contains(cursorpos)
           || bottom_bounds.contains(cursorpos)
           || right_bounds.contains(cursorpos);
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
    buttons_[Buttons::BT_FRIEND]->set_state(bt_state);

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

    farm_name_.change_text("");
    farm_level_text_ = "1";
}

void UICharInfo::show_bottom_window(uint16_t buttonid) {
    bool was_personality_enabled = personality_enabled_;
    bool was_collect_enabled = collect_enabled_;
    bool was_damage_enabled = damage_enabled_;
    personality_enabled_ = false;
    collect_enabled_ = false;
    damage_enabled_ = false;

    switch (buttonid) {
        case Buttons::BT_PERSONALITY:
            personality_enabled_ = !was_personality_enabled;
            break;
        case Buttons::BT_COLLECT:
            collect_enabled_ = !was_collect_enabled;
            break;
        case Buttons::BT_DAMAGE: damage_enabled_ = !was_damage_enabled; break;
    }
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

            // The look seeds every character with placeholder clothes (TOP_DEFAULT_ID /
            // BOTTOM_DEFAULT_ID) so a naked body still draws; those are not pieces he wears
            // and must not take a cell in the list.
            if (item_id == Clothing::TOP_DEFAULT_ID
                || item_id == Clothing::BOTTOM_DEFAULT_ID) {
                continue;
            }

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

    if (item_enabled_ && is_in_range(cursorpos)) {
        clear_item_tooltip();
    }

    return dstate;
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

bool UICharInfo::is_in_drag_range(Point<int16_t> cursorpos) const {
    // The open item panel never carries the window: a finger put down anywhere on it either
    // taps a piece or swipes the list (the touch layer commits a vertical swipe to send_scroll
    // before any hold). The window is carried by its own title strip only.
    auto bounds = Rectangle<int16_t>(position_, position_ + drag_area_);

    return bounds.contains(cursorpos);
}
}  // namespace ms