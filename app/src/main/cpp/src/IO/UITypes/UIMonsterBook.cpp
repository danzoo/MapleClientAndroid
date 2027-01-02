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
#include "UIMonsterBook.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

#include "../../Audio/Audio.h"
#include "../../Character/Inventory/InventoryType.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/PlayerPackets.h"
#include "../../Util/GameInfo.h"
#include "../../Util/StringHandling.h"
#include "../Components/MapleButton.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "../Window.h"

namespace ms {
namespace {
    constexpr int16_t BOOK_W = 475;
    constexpr int16_t BOOK_H = 349;

    constexpr int16_t SLOT_COLS = 5;
    constexpr int16_t SLOT_ROWS = 5;
    constexpr int16_t CARDS_PER_PAGE = SLOT_COLS * SLOT_ROWS;
    constexpr Point<int16_t> CARD_SLOT_POS(39, 30);
    constexpr int16_t CARD_SLOT_W = 174;
    constexpr int16_t CARD_SLOT_H = 256;
    constexpr int16_t SLOT_HOLE_W = 27;
    constexpr int16_t SLOT_HOLE_H = 38;
    constexpr int16_t SLOT_HOLE_X0 = 8;
    constexpr int16_t SLOT_HOLE_Y0 = 31;
    constexpr int16_t SLOT_PITCH_X = 33;
    constexpr int16_t SLOT_PITCH_Y = 45;
    constexpr int16_t SLOT_FRAME_W = 31;
    constexpr int16_t SLOT_FRAME_H = 42;

    constexpr Rectangle<int16_t> SEARCH_BOUNDS(Point<int16_t>(49, 32),
                                               Point<int16_t>(161, 47));
    constexpr Point<int16_t> SEARCH_HINT_POS(53, 32);
    constexpr Point<int16_t> SEARCH_BUTTON_OFFSET(134, 4);

    constexpr Point<int16_t> INFO_TAB_POS(-7, 25);
    constexpr Point<int16_t> INFO_TAB_SELECTED_POS(-7, 23);
    constexpr int16_t LEFT_TAB_X = 1;
    constexpr int16_t LEFT_TAB_SELECTED_X = 6;
    constexpr int16_t LEFT_TAB_Y0 = 78;
    constexpr int16_t LEFT_TAB_PITCH = 27;

    constexpr int16_t INFO_PAGE_X = 42;
    constexpr int16_t INFO_PAGE_Y = 78;
    constexpr int16_t INFO_VALUE_X = 108;

    constexpr int16_t RIGHT_X = 253;
    constexpr int16_t RIGHT_Y = 56;
    constexpr int16_t RIGHT_W = 182;
    constexpr int16_t RIGHT_H = 250;
    constexpr int16_t RIGHT_TAB_X = 455;
    constexpr int16_t RIGHT_TAB_SELECTED_X = 439;
    constexpr int16_t RIGHT_TAB_Y = 25;
    constexpr int16_t RIGHT_TAB_NORMAL_W = 51;
    constexpr int16_t RIGHT_TAB_SELECTED_W = 62;
    constexpr int16_t RIGHT_TAB_HIT_RIGHT = 507;

    constexpr int16_t DETAIL_SLIDER_X = RIGHT_X + RIGHT_W + 3;
    constexpr int16_t CONTEXT_W = 88;
    constexpr int16_t CONTEXT_H = 39;

    constexpr Point<int16_t> PREV_BUTTON_POS(85, 291);
    constexpr Point<int16_t> NEXT_BUTTON_POS(140, 291);
    constexpr Point<int16_t> PAGE_TEXT_POS(125, 287);
    constexpr Point<int16_t> CLOSE_BUTTON_POS(428, 10);

    constexpr int16_t DROP_ROW_H = 34;
    constexpr int16_t DROP_ICON_CELL = 32;
    constexpr int64_t DROPS_TIMEOUT_MS = 5000;
    constexpr int16_t MAP_ROW_H = 22;
    constexpr int16_t EPISODE_ROW_H = 16;

    int16_t right_tab_y(int tab) {
        return static_cast<int16_t>(RIGHT_TAB_Y
                                    + (tab > 0 ? 39 + (tab - 1) * 37 : 0));
    }

    int16_t right_tab_height(int tab) {
        return static_cast<int16_t>(tab == 0 ? 39 : 37);
    }

    std::string lower_ascii(std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A'))
                                          : c;
        });
        return text;
    }
}  // namespace

UIMonsterBook::UIMonsterBook() : UIDragElement<PosMONSTERBOOK>() {
    img::node book_node = img::wz::ui["UIWindow.img"]["MonsterBook"];
    img::node backgrnd = book_node["backgrnd"];

    const Texture bg_texture(backgrnd);
    const Point<int16_t> dimensions = bg_texture.get_dimensions();
    dimension_ = dimensions;
    drag_area_ = dimensions;
    sprites_.emplace_back(backgrnd, bg_texture.get_origin());

    card_slot_ = book_node["cardSlot"];
    info_page_ = book_node["infoPage"];
    select_tex_ = book_node["select"];
    full_mark_ = book_node["fullMark"];

    info_tab_normal_ = book_node["LeftTabInfo"]["0"]["normal"]["0"];
    info_tab_selected_ = book_node["LeftTabInfo"]["0"]["selected"]["0"];

    for (int i = 0; i < 9; i++) {
        img::node tab = book_node["LeftTab"][i];
        left_tab_normal_[i] = tab["normal"]["0"];
        left_tab_selected_[i] = tab["selected"]["0"];
    }

    for (int i = 0; i < 4; i++) {
        img::node tab = book_node["RightTab"][i];
        right_tab_normal_[i] = tab["normal"]["0"];
        right_tab_selected_[i] = tab["selected"]["0"];
        right_tab_disabled_[i] = tab["disabled"]["0"];
    }

    for (int i = 0; i < 8; i++) {
        book_icons_[i] = book_node["icon"][i];
    }

    buttons_[Buttons::BT_CLOSE] =
        std::make_unique<MapleButton>(book_node["BtClose"], CLOSE_BUTTON_POS);
    buttons_[Buttons::BT_SEARCH] =
        std::make_unique<MapleButton>(book_node["BtSearch"],
                                      CARD_SLOT_POS + SEARCH_BUTTON_OFFSET);
    buttons_[Buttons::BT_PREV] =
        std::make_unique<MapleButton>(book_node["arrowLeft"],
                                      PREV_BUTTON_POS);
    buttons_[Buttons::BT_NEXT] =
        std::make_unique<MapleButton>(book_node["arrowRight"],
                                      NEXT_BUTTON_POS);

    search_ = Textfield(Text::Font::A11M,
                        Text::Alignment::LEFT,
                        Color::Name::MINESHAFT,
                        SEARCH_BOUNDS,
                        12);
    search_.set_enter_callback([this](std::string) { apply_search(); });

    placeholder_ = Text(Text::Font::A11M,
                        Text::Alignment::LEFT,
                        Color::Name::BOULDER,
                        UIStrings::MonsterBook::SEARCH_HINT);

    detail_slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                            Range<int16_t>(RIGHT_Y + 4, RIGHT_Y + RIGHT_H - 9),
                            DETAIL_SLIDER_X,
                            1,
                            1,
                            [this](bool upwards) {
                                change_detail_row(detail_row_
                                                  + (upwards ? -1 : 1));
                            });
    detail_slider_.setenabled(false);

    name_text_ = Text(Text::Font::A13B,
                      Text::Alignment::CENTER,
                      Color::Name::TOBACCOBROWN,
                      "");
    progress_text_ = Text(Text::Font::A11M,
                          Text::Alignment::LEFT,
                          Color::Name::BOULDER,
                          "");
    episode_text_ = Text(Text::Font::A12M,
                         Text::Alignment::LEFT,
                         Color::Name::MINESHAFT,
                         "",
                         RIGHT_W - 8,
                         true,
                         2);
    detail_hint_ = Text(Text::Font::A12M,
                        Text::Alignment::CENTER,
                        Color::Name::BOULDER,
                        "",
                        RIGHT_W - 16,
                        true,
                        2);
    grid_hint_ = Text(Text::Font::A12M,
                      Text::Alignment::CENTER,
                      Color::Name::BOULDER,
                      "",
                      160);
    page_text_ = Text(Text::Font::A11M,
                      Text::Alignment::CENTER,
                      Color::Name::EMPEROR,
                      "");
    mob_missing_ = Text(Text::Font::A12M,
                        Text::Alignment::CENTER,
                        Color::Name::BOULDER,
                        UIStrings::MonsterBook::NO_IMAGE);

    info_lvl_ = Text(Text::Font::A11M,
                     Text::Alignment::LEFT,
                     Color::Name::MINESHAFT,
                     "");
    info_total_ = Text(Text::Font::A11M,
                       Text::Alignment::LEFT,
                       Color::Name::MINESHAFT,
                       "");
    info_special_ = Text(Text::Font::A11M,
                         Text::Alignment::LEFT,
                         Color::Name::MINESHAFT,
                         "");
    info_basic_ = Text(Text::Font::A11M,
                       Text::Alignment::LEFT,
                       Color::Name::MINESHAFT,
                       "");
    info_cover_ = Text(Text::Font::A11M,
                       Text::Alignment::LEFT,
                       Color::Name::MINESHAFT,
                       "");

    build_catalog();
    last_revision_ = book().get_revision();

    const int32_t cover_id = book().get_cover();

    if (const int16_t cover_card = MonsterBook::card_index(cover_id);
        cover_card >= 0) {
        const int cover_catalog = catalog_for_card_index(cover_card);

        if (cover_catalog >= 0) {
            selected_ = cover_catalog;
            tier_ = catalog_[cover_catalog].tier;
        }
    }

    if (selected_ < 0) {
        for (size_t i = 0; i < catalog_.size(); i++) {
            if (card_owned(static_cast<int>(i))) {
                selected_ = static_cast<int>(i);
                tier_ = catalog_[i].tier;
                break;
            }
        }
    }

    reload_selection();
    refresh_info_page();
    update_buttons();
}

const MonsterBook &UIMonsterBook::book() const {
    return Stage::get().get_player().get_monsterbook();
}

void UIMonsterBook::build_catalog() {
    img::node root = img::wz::item["Consume"]["0238.img"];

    if (!root) {
        return;
    }

    for (const img::node &entry : root) {
        const std::string name = entry.name();

        if (name.size() < 4) {
            continue;
        }

        int32_t item_id = 0;

        try {
            item_id = std::stoi(name);
        } catch (const std::exception &) {
            continue;
        }

        if (item_id / 10000 != 238) {
            continue;
        }

        const int32_t mob_id = static_cast<int32_t>(
            entry["info"]["mob"].get_integer(0));

        if (mob_id <= 0) {
            continue;
        }

        CardInfo info;
        info.item_id = item_id;
        info.mob_id = mob_id;
        info.index = static_cast<int16_t>(item_id % 10000);
        info.tier = static_cast<int8_t>(
            std::clamp<int32_t>((item_id / 1000) - 2380, 0, 8));
        info.mob_name = lookup_mob_name(mob_id);
        info.icon = entry["info"]["iconRaw"];
        catalog_.push_back(std::move(info));
    }

    std::sort(catalog_.begin(),
              catalog_.end(),
              [](const CardInfo &a, const CardInfo &b) {
                  return a.item_id < b.item_id;
              });

    for (size_t i = 0; i < catalog_.size(); i++) {
        tier_lists_[catalog_[i].tier].push_back(static_cast<int>(i));
        catalog_by_card_[catalog_[i].index] = static_cast<int>(i);
    }

    special_total_ = static_cast<int16_t>(tier_lists_[8].size());
    basic_total_ = static_cast<int16_t>(catalog_.size() - tier_lists_[8].size());
}

std::string UIMonsterBook::lookup_mob_name(int32_t mob_id) {
    std::string name =
        img::wz::string["Mob.img"][std::to_string(mob_id)]["name"];

    if (name.empty()) {
        name = UIStrings::MonsterBook::MONSTER_PREFIX + std::to_string(mob_id);
    }

    return name;
}

std::string UIMonsterBook::map_name(int32_t map_id) {
    std::string name = NxHelper::Map::get_map_info_by_id(map_id).name;

    if (name.empty()) {
        name = UIStrings::MonsterBook::MAP_PREFIX + std::to_string(map_id);
    }

    return name;
}

std::string UIMonsterBook::clean_text(std::string text) {
    std::string out;
    out.reserve(text.size());

    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\\' && i + 1 < text.size() && text[i + 1] == 'n') {
            out.push_back('\n');
            i++;
        } else {
            out.push_back(text[i]);
        }
    }

    return out;
}

std::string UIMonsterBook::trim_text(const std::string &text,
                                     int16_t max_width,
                                     Text::Font font) {
    Text label(font, Text::Alignment::LEFT, Color::Name::BLACK, text);

    if (label.width() <= max_width) {
        return text;
    }

    std::string trimmed = text;

    while (!trimmed.empty() && label.width() > max_width) {
        size_t end = trimmed.size() - 1;

        while (end > 0
               && (static_cast<unsigned char>(trimmed[end]) & 0xC0) == 0x80) {
            --end;
        }

        trimmed.erase(end);
        label.change_text(trimmed + "..");
    }

    return trimmed + "..";
}

const std::vector<int> &UIMonsterBook::current_list() const {
    return query_.empty() ? tier_lists_[tier_] : search_results_;
}

int16_t UIMonsterBook::page_count() const {
    const int size = static_cast<int>(current_list().size());
    return static_cast<int16_t>(std::max(1, (size + CARDS_PER_PAGE - 1) / CARDS_PER_PAGE));
}

int UIMonsterBook::catalog_at_slot(int slot) const {
    if (slot < 0 || slot >= CARDS_PER_PAGE) {
        return -1;
    }

    const auto &list = current_list();
    const int pos = page_ * CARDS_PER_PAGE + slot;

    if (pos < 0 || pos >= static_cast<int>(list.size())) {
        return -1;
    }

    return list[pos];
}

int UIMonsterBook::catalog_for_card_index(int16_t card_index) const {
    const auto iter = catalog_by_card_.find(card_index);
    return iter == catalog_by_card_.end() ? -1 : iter->second;
}

bool UIMonsterBook::card_owned(int catalog_index) const {
    return catalog_index >= 0
           && catalog_index < static_cast<int>(catalog_.size())
           && book().has_card(catalog_[catalog_index].index);
}

int8_t UIMonsterBook::card_level(int catalog_index) const {
    if (catalog_index < 0
        || catalog_index >= static_cast<int>(catalog_.size())) {
        return 0;
    }

    return book().get_card_level(catalog_[catalog_index].index);
}

const Texture &UIMonsterBook::card_texture(int catalog_index) const {
    auto iter = card_textures_.find(catalog_index);

    if (iter == card_textures_.end()) {
        const Texture tex(catalog_[catalog_index].icon);
        iter = card_textures_.emplace(catalog_index, tex).first;
    }

    return iter->second;
}

int32_t UIMonsterBook::drop_item_at(Point<int16_t> cursorpos) const {
    if (right_tab_ != 2 || detail_locked_ || selected_ < 0) {
        return 0;
    }

    const Point<int16_t> rel = cursorpos - position_;

    if (rel.x() < RIGHT_X + 4 || rel.x() > RIGHT_X + RIGHT_W) {
        return 0;
    }

    for (const DropCell &cell : drop_cells_) {
        const int16_t relrow = static_cast<int16_t>(cell.row - detail_row_);

        if (relrow < 0 || relrow >= detail_visible_rows_) {
            continue;
        }

        const int16_t y = static_cast<int16_t>(
            RIGHT_Y + 2 + relrow * detail_step_px_);

        if (rel.y() >= y && rel.y() < y + detail_step_px_) {
            return cell.item_id;
        }
    }

    return 0;
}

void UIMonsterBook::apply_search() {
    query_ = search_.get_text();
    search_results_.clear();

    if (!query_.empty()) {
        const std::string needle = lower_ascii(query_);

        for (size_t i = 0; i < catalog_.size(); i++) {
            if (lower_ascii(catalog_[i].mob_name).find(needle)
                != std::string::npos) {
                search_results_.push_back(static_cast<int>(i));
            }
        }
    }

    info_mode_ = false;
    page_ = 0;
    search_.set_state(Textfield::State::NORMAL);
    grid_hint_.change_text(query_.empty()
                               ? ""
                               : (search_results_.empty()
                                      ? UIStrings::MonsterBook::NO_RESULTS
                                      : ""));
    update_buttons();
}

void UIMonsterBook::set_tier(int tier) {
    tier_ = std::clamp(tier, 0, 8);
    page_ = 0;
    query_.clear();
    search_.change_text("");
    search_results_.clear();
    grid_hint_.change_text("");
    update_buttons();
}

void UIMonsterBook::set_info_mode(bool enabled) {
    if (info_mode_ == enabled) {
        return;
    }

    info_mode_ = enabled;

    if (enabled) {
        search_.set_state(Textfield::State::DISABLED);
    } else {
        search_.set_state(Textfield::State::NORMAL);
    }

    update_buttons();
}

void UIMonsterBook::select_card(int catalog_index) {
    if (selected_ == catalog_index) {
        return;
    }

    selected_ = catalog_index;
    reset_drops_state();
    reload_selection();
}

void UIMonsterBook::reload_selection() {
    mob_available_ = false;
    mob_id_ = 0;
    mob_level_ = 0;
    mob_hp_ = 0;
    mob_mp_ = 0;
    mob_exp_ = 0;
    mob_anim_ = Animation();

    if (selected_ >= 0 && card_owned(selected_)) {
        load_mob_detail(catalog_[selected_].mob_id, card_level(selected_));
    }

    refresh_detail();
}

void UIMonsterBook::load_mob_detail(int32_t mob_id, int8_t level) {
    mob_id_ = mob_id;

    const std::string strid = string_format::extend_id(mob_id, 7) + ".img";
    img::node art = img::wz::mob[strid];

    if (!art) {
        return;
    }

    img::node info = art["info"];

    if (!info) {
        return;
    }

    mob_level_ = static_cast<int32_t>(info["level"].get_integer(0));
    mob_hp_ = static_cast<int32_t>(info["maxHP"].get_integer(0));
    mob_mp_ = static_cast<int32_t>(info["maxMP"].get_integer(0));
    mob_exp_ = static_cast<int32_t>(info["exp"].get_integer(0));
    mob_available_ = true;

    img::node anim;

    if (level >= 2 && art["move"].size() > 0) {
        anim = art["move"];
    } else if (art["stand"].size() > 0) {
        anim = art["stand"];
    }

    if (anim) {
        mob_anim_ = Animation(anim);
    }
}

void UIMonsterBook::refresh_detail() {
    basic_texts_.clear();
    basic_positions_.clear();
    drop_cells_.clear();
    map_rows_.clear();
    name_text_.change_text("");
    progress_text_.change_text("");
    episode_text_.change_text("");
    detail_hint_.change_text("");
    detail_locked_ = false;
    detail_row_ = 0;
    detail_total_rows_ = 0;
    detail_visible_rows_ = 0;
    detail_step_px_ = EPISODE_ROW_H;

    auto finish_scroll = [this]() {
        if (detail_visible_rows_ > 0) {
            const int16_t max_scroll = std::max<int16_t>(
                0,
                static_cast<int16_t>(detail_total_rows_ - detail_visible_rows_));
            detail_row_ = std::clamp<int16_t>(detail_row_, 0, max_scroll);
            detail_slider_.setrows(detail_row_,
                                   detail_visible_rows_,
                                   std::max(detail_visible_rows_,
                                            detail_total_rows_));
            detail_slider_.setenabled(max_scroll > 0);
        } else {
            detail_slider_.setenabled(false);
        }
    };

    if (selected_ < 0 || !card_owned(selected_)) {
        detail_locked_ = true;
        detail_hint_.change_text(UIStrings::MonsterBook::NO_CARD_SELECTED);
        finish_scroll();
        return;
    }

    const CardInfo &card = catalog_[selected_];
    const int8_t level = card_level(selected_);
    img::node mb = img::wz::string["MonsterBook.img"][std::to_string(card.mob_id)];

    name_text_.change_text(trim_text(card.mob_name, 170, Text::Font::A13B));

    auto add_basic_line = [this](const std::string &text, int16_t y, bool dim) {
        basic_texts_.emplace_back(Text::Font::A11M,
                                  Text::Alignment::LEFT,
                                  dim ? Color::Name::BOULDER
                                      : Color::Name::MINESHAFT,
                                  text);
        basic_positions_.emplace_back(RIGHT_X + 14, RIGHT_Y + y);
    };

    switch (right_tab_) {
        case 0: {
            std::string progress =
                std::string(UIStrings::MonsterBook::LABEL_CARD_LEVEL) + " "
                + std::to_string(level) + " / 5";

            if (level >= 5) {
                progress += "  ";
                progress += UIStrings::MonsterBook::CARD_FULL;
            }

            progress_text_.change_text(progress);

            const std::string mob_level =
                mob_available_ ? std::to_string(mob_level_) : "?";
            add_basic_line(std::string(UIStrings::MonsterBook::LABEL_LEVEL)
                               + " : Lv." + mob_level,
                           44,
                           false);

            if (level >= 2 && mob_available_) {
                add_basic_line(std::string(UIStrings::MonsterBook::LABEL_HP)
                                   + " : " + std::to_string(mob_hp_),
                               60,
                               false);
                add_basic_line(std::string(UIStrings::MonsterBook::LABEL_MP)
                                   + " : " + std::to_string(mob_mp_),
                               76,
                               false);
                add_basic_line(std::string(UIStrings::MonsterBook::LABEL_EXP)
                                   + " : " + std::to_string(mob_exp_),
                               92,
                               false);
            } else if (level < 2) {
                add_basic_line(UIStrings::MonsterBook::LOCKED_BASIC, 62, true);
            }

            add_basic_line(std::string(UIStrings::MonsterBook::LABEL_KILLS)
                               + " : "
                               + std::to_string(book().get_kill_count(card.mob_id)),
                           108,
                           false);
        } break;
        case 1: {
            if (level < 3) {
                detail_locked_ = true;
                detail_hint_.change_text(
                    UIStrings::MonsterBook::LOCKED_EPISODE);
                break;
            }

            std::string text = mb ? std::string(mb["episode"]) : std::string();
            text = clean_text(std::move(text));

            if (text.empty()) {
                detail_locked_ = true;
                detail_hint_.change_text(UIStrings::MonsterBook::EMPTY_INFO);
                break;
            }

            episode_text_ = Text(Text::Font::A12M,
                                 Text::Alignment::LEFT,
                                 Color::Name::MINESHAFT,
                                 text,
                                 RIGHT_W - 8,
                                 true,
                                 2);
            detail_step_px_ = EPISODE_ROW_H;
            detail_visible_rows_ = RIGHT_H / detail_step_px_;
            detail_total_rows_ = static_cast<int16_t>(
                (episode_text_.height() + detail_step_px_ - 1)
                / detail_step_px_);
        } break;
        case 2: {
            if (level < 4) {
                detail_locked_ = true;
                detail_hint_.change_text(UIStrings::MonsterBook::LOCKED_DROPPING);
                break;
            }

            const int32_t mob_id = card.mob_id;

            if (drops_loaded_mob_ != mob_id) {
                if (drops_failed_mob_ == mob_id) {
                    detail_locked_ = true;
                    detail_hint_.change_text(
                        UIStrings::MonsterBook::DROPS_LOAD_FAILED);
                    break;
                }

                if (drops_loading_mob_ != mob_id) {
                    request_drops(mob_id);
                }

                detail_locked_ = true;
                detail_hint_.change_text(UIStrings::MonsterBook::LOADING_DROPS);
                break;
            }

            int count = 0;

            for (int32_t item_id : drop_ids_) {
                if (item_id <= 0 || item_id / 10000 == 238) {
                    continue;
                }

                DropCell cell;
                cell.item_id = item_id;
                cell.col = 0;
                cell.row = static_cast<int16_t>(count);
                const std::string &item_name = ItemData::get(item_id).get_name();
                cell.name = Text(Text::Font::A11M,
                                 Text::Alignment::LEFT,
                                 Color::Name::MINESHAFT,
                                 trim_text(item_name,
                                           RIGHT_W - 42,
                                           Text::Font::A11M));
                drop_cells_.push_back(std::move(cell));
                count++;
            }

            if (drop_cells_.empty()) {
                detail_locked_ = true;
                detail_hint_.change_text(UIStrings::MonsterBook::EMPTY_INFO);
                break;
            }

            detail_step_px_ = DROP_ROW_H;
            detail_visible_rows_ = (RIGHT_H - 4) / detail_step_px_;
            detail_total_rows_ = static_cast<int16_t>(drop_cells_.size());
        } break;
        case 3: {
            if (level < 5) {
                detail_locked_ = true;
                detail_hint_.change_text(
                    UIStrings::MonsterBook::LOCKED_FOUND_IN);
                break;
            }

            if (mb) {
                for (const img::node &map : mb["map"]) {
                    const int32_t map_id = static_cast<int32_t>(
                        map.get_integer(0));

                    if (map_id <= 0) {
                        continue;
                    }

                    map_rows_.emplace_back(Text(Text::Font::A12M,
                                                Text::Alignment::LEFT,
                                                Color::Name::MINESHAFT,
                                                trim_text(map_name(map_id),
                                                          RIGHT_W - 14,
                                                          Text::Font::A12M)));
                }
            }

            if (map_rows_.empty()) {
                detail_locked_ = true;
                detail_hint_.change_text(UIStrings::MonsterBook::EMPTY_INFO);
                break;
            }

            detail_step_px_ = MAP_ROW_H;
            detail_visible_rows_ = (RIGHT_H - 4) / detail_step_px_;
            detail_total_rows_ = static_cast<int16_t>(map_rows_.size());
        } break;
        default: break;
    }

    finish_scroll();
}

void UIMonsterBook::refresh_info_page() {
    const int level = std::clamp(book().get_book_level(), 1, 8);
    const int total = book().get_total();
    const int normal = book().get_normal_count();
    const int special = book().get_special_count();

    info_lvl_.change_text("Lv." + std::to_string(level));
    info_total_.change_text(std::to_string(total) + "/"
                            + std::to_string(basic_total_ + special_total_));
    info_special_.change_text(std::to_string(special) + "/"
                              + std::to_string(special_total_));
    info_basic_.change_text(std::to_string(normal) + "/"
                            + std::to_string(basic_total_));

    const int16_t cover_card = MonsterBook::card_index(book().get_cover());
    const int cover_catalog = catalog_for_card_index(cover_card);
    info_cover_.change_text(cover_catalog >= 0 ? "" : UIStrings::MonsterBook::NONE);
}

void UIMonsterBook::reset_drops_state() {
    drop_ids_.clear();
    drops_loaded_mob_ = -1;
    drops_loading_mob_ = -1;
    drops_failed_mob_ = -1;
}

void UIMonsterBook::request_drops(int32_t mob_id) {
    drop_ids_.clear();
    drops_loaded_mob_ = -1;
    drops_failed_mob_ = -1;
    drops_loading_mob_ = mob_id;
    drops_request_time_ = std::chrono::steady_clock::now();
    MonsterBookDropsRequestPacket(mob_id).dispatch();
}

void UIMonsterBook::receive_drops(int32_t mob_id, std::vector<int32_t> item_ids) {
    if (drops_loading_mob_ != mob_id) {
        return;
    }

    drops_loading_mob_ = -1;
    drops_loaded_mob_ = mob_id;
    drop_ids_ = std::move(item_ids);

    if (is_active() && right_tab_ == 2 && selected_ >= 0
        && card_owned(selected_) && catalog_[selected_].mob_id == mob_id) {
        refresh_detail();
    }
}

void UIMonsterBook::update_buttons() {
    const bool grid = !info_mode_;
    const int16_t pages = page_count();

    auto *prev = buttons_[Buttons::BT_PREV].get();
    auto *next = buttons_[Buttons::BT_NEXT].get();
    auto *search_btn = buttons_[Buttons::BT_SEARCH].get();

    if (prev) {
        prev->set_active(grid);
        prev->set_state(page_ > 0 ? Button::State::NORMAL
                                  : Button::State::DISABLED);
    }

    if (next) {
        next->set_active(grid);
        next->set_state(page_ + 1 < pages ? Button::State::NORMAL
                                          : Button::State::DISABLED);
    }

    if (search_btn) {
        search_btn->set_active(grid);
    }

    page_text_.change_text(std::to_string(page_ + 1) + " / "
                           + std::to_string(pages));
}

void UIMonsterBook::change_detail_row(int16_t new_row) {
    const int16_t max_scroll = std::max<int16_t>(
        0,
        static_cast<int16_t>(detail_total_rows_ - detail_visible_rows_));
    new_row = std::clamp<int16_t>(new_row, 0, max_scroll);

    if (new_row == detail_row_) {
        return;
    }

    detail_row_ = new_row;

    if (detail_visible_rows_ > 0) {
        detail_slider_.setrows(detail_row_,
                               detail_visible_rows_,
                               std::max(detail_visible_rows_,
                                        detail_total_rows_));
    }
}

void UIMonsterBook::update() {
    UIElement::update();

    if (!info_mode_) {
        search_.update(position_);
    }

    if (mob_available_) {
        mob_anim_.update();
    }

    if (drops_loading_mob_ != -1
        && std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - drops_request_time_)
                   .count()
               > DROPS_TIMEOUT_MS) {
        drops_failed_mob_ = drops_loading_mob_;
        drops_loading_mob_ = -1;

        if (right_tab_ == 2 && detail_locked_ && selected_ >= 0
            && card_owned(selected_)
            && catalog_[selected_].mob_id == drops_failed_mob_) {
            detail_hint_.change_text(
                UIStrings::MonsterBook::DROPS_LOAD_FAILED);
        }
    }

    const uint32_t revision = book().get_revision();

    if (revision != last_revision_) {
        last_revision_ = revision;

        if (selected_ >= 0 && !card_owned(selected_)) {
            selected_ = -1;

            for (size_t i = 0; i < catalog_.size(); i++) {
                if (card_owned(static_cast<int>(i))) {
                    selected_ = static_cast<int>(i);
                    tier_ = catalog_[i].tier;
                    break;
                }
            }

            page_ = 0;
        }

        reload_selection();
        refresh_info_page();
        update_buttons();
    }
}

void UIMonsterBook::toggle_active() {
    if (is_active()) {
        close();
    } else {
        UIElement::toggle_active();

        if (right_tab_ == 2) {
            reset_drops_state();
            refresh_detail();
        }
    }
}

void UIMonsterBook::draw_at(const Texture &tex,
                            Point<int16_t> top_left,
                            float alpha) const {
    if (!tex.is_valid()) {
        return;
    }

    (void)alpha;
    const Point<int16_t> origin = tex.get_origin();
    tex.draw(DrawArgument(top_left + origin + position_));
}

void UIMonsterBook::draw(float alpha) const {
    draw_sprites(alpha);
    draw_left_page(alpha);
    draw_right_page(alpha);
    draw_buttons(alpha);
}

void UIMonsterBook::draw_left_page(float alpha) const {
    draw_at(info_mode_ ? info_tab_selected_ : info_tab_normal_,
            info_mode_ ? INFO_TAB_SELECTED_POS : INFO_TAB_POS,
            alpha);

    for (int i = 0; i < 9; i++) {
        const int16_t y = left_tab_y(i);

        if (!info_mode_ && i == tier_) {
            draw_at(left_tab_selected_[i],
                    Point<int16_t>(LEFT_TAB_SELECTED_X, y),
                    alpha);
        } else {
            draw_at(left_tab_normal_[i], Point<int16_t>(LEFT_TAB_X, y), alpha);
        }
    }

    if (info_mode_) {
        draw_info_page(alpha);
    } else {
        draw_grid(alpha);
    }
}

void UIMonsterBook::draw_grid(float alpha) const {
    draw_at(card_slot_, CARD_SLOT_POS, alpha);

    if (search_.get_state() == Textfield::State::NORMAL && search_.empty()) {
        placeholder_.draw(position_ + SEARCH_HINT_POS);
    }

    search_.draw(position_);

    const auto &list = current_list();

    page_text_.draw(position_ + PAGE_TEXT_POS);

    if (list.empty()) {
        grid_hint_.draw(position_
                        + Point<int16_t>(CARD_SLOT_POS.x() + CARD_SLOT_W / 2,
                                         CARD_SLOT_POS.y() + 132));
        return;
    }

    for (int slot = 0; slot < CARDS_PER_PAGE; slot++) {
        const int catalog_index = catalog_at_slot(slot);

        if (catalog_index < 0) {
            break;
        }

        if (!card_owned(catalog_index)) {
            continue;
        }

        const Point<int16_t> hole = card_hole_origin(slot);
        const Point<int16_t> frame = card_frame_origin(slot);
        const Texture &art = card_texture(catalog_index);

        if (art.is_valid()) {
            const int16_t ax = static_cast<int16_t>(hole.x()
                                                    + (SLOT_HOLE_W - art.width()) / 2);
            const int16_t ay = static_cast<int16_t>(hole.y()
                                                    + (SLOT_HOLE_H - art.height()) / 2);
            draw_at(art, Point<int16_t>(ax, ay), alpha);
        }

        if (selected_ == catalog_index) {
            draw_at(select_tex_, frame, alpha);
        }

        if (card_level(catalog_index) >= 5) {
            draw_at(full_mark_,
                    frame + Point<int16_t>(SLOT_FRAME_W - 8, 2),
                    alpha);
        }
    }
}

void UIMonsterBook::draw_info_page(float alpha) const {
    const Point<int16_t> info(INFO_PAGE_X, INFO_PAGE_Y);
    draw_at(info_page_, info, alpha);

    // The baked label rows sit at ink centres 8 / 59 / 93 / 111 / 148 in infoPage.
    auto align_y = [&info](const Text &text, int16_t target_center) {
        const Text::VerticalInk ink = text.ink_vertical();
        return info.y()
               + static_cast<int16_t>(target_center
                                      - (ink.top + ink.bottom) / 2);
    };

    const int level = std::clamp(book().get_book_level(), 1, 8);
    draw_at(book_icons_[static_cast<size_t>(level - 1)],
            Point<int16_t>(static_cast<int16_t>(info.x() + INFO_VALUE_X),
                           static_cast<int16_t>(info.y() + 8 - 13)),
            alpha);
    info_lvl_.draw(position_
                   + Point<int16_t>(static_cast<int16_t>(info.x() + INFO_VALUE_X + 25),
                                    align_y(info_lvl_, 8)));
    info_total_.draw(position_
                     + Point<int16_t>(static_cast<int16_t>(info.x() + INFO_VALUE_X),
                                      align_y(info_total_, 59)));
    info_special_.draw(position_
                       + Point<int16_t>(static_cast<int16_t>(info.x() + INFO_VALUE_X),
                                        align_y(info_special_, 93)));
    info_basic_.draw(position_
                     + Point<int16_t>(static_cast<int16_t>(info.x() + INFO_VALUE_X),
                                      align_y(info_basic_, 111)));

    const int16_t cover_card = MonsterBook::card_index(book().get_cover());
    const int cover_catalog = catalog_for_card_index(cover_card);

    if (cover_catalog >= 0 && card_owned(cover_catalog)) {
        const Texture &art = card_texture(cover_catalog);

        if (art.is_valid()) {
            draw_at(art,
                    Point<int16_t>(static_cast<int16_t>(info.x() + INFO_VALUE_X),
                                   static_cast<int16_t>(info.y() + 148 - 19)),
                    alpha);
        }
    } else if (!info_cover_.empty()) {
        info_cover_.draw(position_
                         + Point<int16_t>(static_cast<int16_t>(info.x() + INFO_VALUE_X),
                                          align_y(info_cover_, 148)));
    }
}

void UIMonsterBook::draw_right_tabs(float alpha) const {
    for (int i = 0; i < 4; i++) {
        const int16_t y = right_tab_y(i);
        const bool selected = (i == right_tab_);
        const Point<int16_t> base(selected ? RIGHT_TAB_SELECTED_X : RIGHT_TAB_X,
                                  y);

        if (selected) {
            draw_at(right_tab_selected_[i], base, alpha);
        } else {
            draw_at(right_tab_locked(i) ? right_tab_disabled_[i]
                                        : right_tab_normal_[i],
                    base,
                    alpha);
        }
    }
}

bool UIMonsterBook::right_tab_locked(int tab) const {
    if (tab <= 0) {
        return false;
    }

    if (selected_ < 0 || !card_owned(selected_)) {
        return true;
    }

    const int8_t level = card_level(selected_);

    switch (tab) {
        case 1: return level < 3;
        case 2: return level < 4;
        case 3: return level < 5;
        default: return false;
    }
}

void UIMonsterBook::draw_right_page(float alpha) const {
    draw_right_tabs(alpha);

    if (selected_ >= 0 && card_owned(selected_) && !name_text_.empty()) {
        const Text::VerticalInk ink = name_text_.ink_vertical();
        const int16_t title_y = static_cast<int16_t>(36
                                                     - (ink.top + ink.bottom) / 2);
        name_text_.draw(position_ + Point<int16_t>(352, title_y));
    }

    if (!detail_locked_ && selected_ >= 0 && card_owned(selected_)) {
        switch (right_tab_) {
            case 0: draw_basic_info(alpha); break;
            case 1: draw_episode(alpha); break;
            case 2: draw_dropping(alpha); break;
            case 3: draw_found_in(alpha); break;
            default: break;
        }
    } else {
        detail_hint_.draw(position_
                          + Point<int16_t>(RIGHT_X + RIGHT_W / 2,
                                           RIGHT_Y + 24));
    }

    if (detail_slider_.isenabled()) {
        detail_slider_.draw(position_);
    }
}

void UIMonsterBook::draw_basic_info(float alpha) const {
    if (selected_ < 0) {
        return;
    }

    const Texture &art = card_texture(selected_);

    if (art.is_valid()) {
        const int16_t ax = static_cast<int16_t>(RIGHT_X + 12
                                                + (SLOT_FRAME_W - art.width()) / 2);
        const int16_t ay = static_cast<int16_t>(RIGHT_Y + 2
                                                + (SLOT_FRAME_H - art.height()) / 2);
        draw_at(art, Point<int16_t>(ax, ay), alpha);
    }

    progress_text_.draw(position_
                        + Point<int16_t>(RIGHT_X + 46, RIGHT_Y + 10));

    for (size_t i = 0; i < basic_texts_.size()
                       && i < basic_positions_.size();
         i++) {
        basic_texts_[i].draw(position_ + basic_positions_[i]);
    }

    if (mob_available_) {
        const Point<int16_t> dims = mob_anim_.get_dimensions();

        if (dims.x() > 0 && dims.y() > 0) {
            float scale = std::min(1.0f,
                                   std::min((RIGHT_W - 8.0f) / dims.x(),
                                            120.0f / dims.y()));
            scale = std::max(scale, 0.1f);
            const Point<int16_t> feet(RIGHT_X + RIGHT_W / 2,
                                      RIGHT_Y + RIGHT_H - 10);
            mob_anim_.draw(DrawArgument(position_ + feet,
                                        scale,
                                        scale,
                                        1.0f),
                           1.0f);
        } else {
            mob_missing_.draw(position_
                              + Point<int16_t>(RIGHT_X + RIGHT_W / 2,
                                               RIGHT_Y + 150));
        }
    } else {
        mob_missing_.draw(position_
                          + Point<int16_t>(RIGHT_X + RIGHT_W / 2,
                                           RIGHT_Y + 150));
    }
}

void UIMonsterBook::draw_episode(float) const {
    const Range<int16_t> clip(position_.y() + RIGHT_Y,
                              position_.y() + RIGHT_Y + RIGHT_H);
    episode_text_.draw(position_
                           + Point<int16_t>(RIGHT_X + 9,
                                            RIGHT_Y + 4
                                                - detail_row_
                                                      * detail_step_px_),
                       clip);
}

void UIMonsterBook::draw_dropping(float) const {
    const Range<int16_t> clip(position_.y() + RIGHT_Y,
                              position_.y() + RIGHT_Y + RIGHT_H);

    for (const DropCell &cell : drop_cells_) {
        const int16_t rel = static_cast<int16_t>(cell.row - detail_row_);

        if (rel < 0 || rel >= detail_visible_rows_) {
            continue;
        }

        const int16_t x = static_cast<int16_t>(RIGHT_X + 12);
        const int16_t y = static_cast<int16_t>(
            RIGHT_Y + 2 + rel * detail_step_px_);
        const ItemData &data = ItemData::get(cell.item_id);
        const Texture &icon = data.get_icon(false);

        if (icon.is_valid()) {
            // Icons come in assorted sizes (22..35 px) with origins meant for a 32 px cell; centre
            // each one in the row's cell instead of pinning its top-left, which left the right
            // edges and the gaps between rows ragged.
            const Point<int16_t> dim = icon.get_dimensions();
            draw_at(icon,
                    Point<int16_t>(
                        static_cast<int16_t>(x + (DROP_ICON_CELL - dim.x()) / 2),
                        static_cast<int16_t>(y + (detail_step_px_ - DROP_ICON_CELL) / 2
                                             + (DROP_ICON_CELL - dim.y()) / 2)));
        }

        const Text::VerticalInk ink = cell.name.ink_vertical();
        cell.name.draw(
            position_
                + Point<int16_t>(x + 34,
                                 static_cast<int16_t>(
                                     y + detail_step_px_ / 2
                                     - (ink.top + ink.bottom) / 2)),
            clip);
    }
}

void UIMonsterBook::draw_found_in(float) const {
    const Range<int16_t> clip(position_.y() + RIGHT_Y,
                              position_.y() + RIGHT_Y + RIGHT_H);

    for (size_t i = 0; i < map_rows_.size(); i++) {
        const int16_t rel = static_cast<int16_t>(
            static_cast<int16_t>(i) - detail_row_);

        if (rel < 0 || rel >= detail_visible_rows_) {
            continue;
        }

        const int16_t y = static_cast<int16_t>(
            RIGHT_Y + 4 + rel * detail_step_px_);
        map_rows_[i].draw(position_ + Point<int16_t>(RIGHT_X + 16, y), clip);
    }
}

Point<int16_t> UIMonsterBook::card_hole_origin(int slot) const {
    const int col = slot % SLOT_COLS;
    const int row = slot / SLOT_COLS;

    return CARD_SLOT_POS
           + Point<int16_t>(
               static_cast<int16_t>(SLOT_HOLE_X0 + col * SLOT_PITCH_X),
               static_cast<int16_t>(SLOT_HOLE_Y0 + row * SLOT_PITCH_Y));
}

Point<int16_t> UIMonsterBook::card_frame_origin(int slot) const {
    const Point<int16_t> hole = card_hole_origin(slot);
    return Point<int16_t>(static_cast<int16_t>(hole.x() - 2),
                          static_cast<int16_t>(hole.y() - 2));
}

Rectangle<int16_t> UIMonsterBook::right_tab_rect(int tab) const {
    const int16_t x = tab == right_tab_ ? RIGHT_TAB_SELECTED_X : RIGHT_TAB_X;
    const int16_t w = tab == right_tab_ ? RIGHT_TAB_SELECTED_W
                                        : RIGHT_TAB_NORMAL_W;
    const int16_t y = right_tab_y(tab);
    return Rectangle<int16_t>(
        Point<int16_t>(x, y),
        Point<int16_t>(static_cast<int16_t>(x + w),
                       static_cast<int16_t>(y + right_tab_height(tab))));
}

int16_t UIMonsterBook::left_tab_y(int tier) {
    return static_cast<int16_t>(LEFT_TAB_Y0 + tier * LEFT_TAB_PITCH);
}

int UIMonsterBook::card_slot_at(Point<int16_t> cursorpos) const {
    const Point<int16_t> rel = cursorpos - position_ - CARD_SLOT_POS;

    if (rel.x() < 0 || rel.y() < 0 || rel.x() >= CARD_SLOT_W
        || rel.y() >= CARD_SLOT_H) {
        return -1;
    }

    for (int row = 0; row < SLOT_ROWS; row++) {
        for (int col = 0; col < SLOT_COLS; col++) {
            const int16_t fx = static_cast<int16_t>(
                SLOT_HOLE_X0 - 2 + col * SLOT_PITCH_X);
            const int16_t fy = static_cast<int16_t>(
                SLOT_HOLE_Y0 - 2 + row * SLOT_PITCH_Y);
            const Rectangle<int16_t> frame(Point<int16_t>(fx, fy),
                                           Point<int16_t>(
                                               static_cast<int16_t>(fx
                                                                    + SLOT_FRAME_W),
                                               static_cast<int16_t>(fy
                                                                    + SLOT_FRAME_H)));

            if (frame.contains(rel)) {
                return row * SLOT_COLS + col;
            }
        }
    }

    return -1;
}

bool UIMonsterBook::info_tab_at(Point<int16_t> cursorpos) const {
    const Rectangle<int16_t> rect(Point<int16_t>(-9, 18),
                                  Point<int16_t>(34, 62));
    return rect.contains(cursorpos - position_);
}

int UIMonsterBook::left_tab_at(Point<int16_t> cursorpos) const {
    const Point<int16_t> rel = cursorpos - position_;

    for (int i = 0; i < 9; i++) {
        const int16_t y = left_tab_y(i);
        const bool selected = !info_mode_ && i == tier_;
        const int16_t x = selected ? LEFT_TAB_SELECTED_X : LEFT_TAB_X;
        const int16_t w = selected ? 42 : 20;
        const int16_t hit_x0 = static_cast<int16_t>(std::max<int16_t>(0, x - 2));
        const int16_t hit_x1 = static_cast<int16_t>(x + w + 2);
        const Rectangle<int16_t> tab_rect(Point<int16_t>(hit_x0, static_cast<int16_t>(y - 2)),
                                          Point<int16_t>(hit_x1,
                                                         static_cast<int16_t>(y + 22)));

        if (tab_rect.contains(rel)) {
            return i;
        }
    }

    return -1;
}

int UIMonsterBook::right_tab_at(Point<int16_t> cursorpos) const {
    const Point<int16_t> rel = cursorpos - position_;

    for (int i = 0; i < 4; i++) {
        if (right_tab_rect(i).contains(rel)) {
            return i;
        }
    }

    return -1;
}

bool UIMonsterBook::in_search_field(Point<int16_t> cursorpos) const {
    if (info_mode_) {
        return false;
    }

    return SEARCH_BOUNDS.contains(cursorpos - position_);
}

bool UIMonsterBook::in_grid_area(Point<int16_t> cursorpos) const {
    if (info_mode_) {
        return false;
    }

    const Rectangle<int16_t> area(
        CARD_SLOT_POS,
        CARD_SLOT_POS + Point<int16_t>(CARD_SLOT_W, CARD_SLOT_H));
    return area.contains(cursorpos - position_);
}

bool UIMonsterBook::in_right_area(Point<int16_t> cursorpos) const {
    const Rectangle<int16_t> area(
        Point<int16_t>(RIGHT_X - 6, 4),
        Point<int16_t>(DETAIL_SLIDER_X + 12, RIGHT_Y + RIGHT_H + 4));
    return area.contains(cursorpos - position_);
}

bool UIMonsterBook::is_in_range(Point<int16_t> cursorpos) const {
    if (UIElement::is_in_range(cursorpos) || info_tab_at(cursorpos)) {
        return true;
    }

    const Point<int16_t> rel = cursorpos - position_;

    for (int i = 0; i < 4; i++) {
        if (right_tab_rect(i).contains(rel)) {
            return true;
        }
    }

    return false;
}

bool UIMonsterBook::is_in_drag_range(Point<int16_t> cursorpos) const {
    if (!is_in_range(cursorpos)) {
        return false;
    }

    uint16_t buttonid = 0;

    if (button_at(cursorpos, buttonid)) {
        return false;
    }

    if (in_search_field(cursorpos)) {
        return false;
    }

    if (info_tab_at(cursorpos) || left_tab_at(cursorpos) >= 0
        || right_tab_at(cursorpos) >= 0) {
        return false;
    }

    const Point<int16_t> rel = cursorpos - position_;

    if (rel.x() >= RIGHT_TAB_SELECTED_X && rel.x() <= RIGHT_TAB_HIT_RIGHT) {
        return false;
    }

    if (detail_slider_.isenabled()
        && detail_slider_.contains(rel)) {
        return false;
    }

    if (!info_mode_ && card_slot_at(cursorpos) >= 0) {
        return false;
    }

    if (!info_mode_ && right_tab_ != 0 && !detail_locked_) {
        const Rectangle<int16_t> detail_area(
            Point<int16_t>(RIGHT_X, RIGHT_Y),
            Point<int16_t>(static_cast<int16_t>(RIGHT_X + RIGHT_W),
                           static_cast<int16_t>(RIGHT_Y + RIGHT_H)));

        if (detail_area.contains(rel)) {
            return false;
        }
    }

    return true;
}

Cursor::State UIMonsterBook::send_cursor(bool clicked,
                                         Point<int16_t> cursorpos) {
    if (dragged_) {
        Cursor::State dstate = UIDragElement::send_cursor(clicked, cursorpos);

        if (dragged_) {
            return dstate;
        }
    }

    const Point<int16_t> relative = cursorpos - position_;

    if (!info_mode_) {
        if (Cursor::State new_state = search_.send_cursor(cursorpos, clicked)) {
            search_.update(position_);
            return new_state;
        }

        search_.update(position_);
    }

    if (detail_slider_.isenabled()) {
        if (Cursor::State new_state =
                detail_slider_.send_cursor(relative, clicked)) {
            return new_state;
        }
    }

    if (clicked) {
        UI::get().clear_tooltip(Tooltip::Parent::MONSTER_BOOK);

        if (const int32_t item_id = drop_item_at(cursorpos); item_id > 0) {
            if (InventoryType::is_equip_item(item_id)) {
                UI::get().show_goods(Tooltip::Parent::MONSTER_BOOK,
                                     item_id,
                                     cursorpos);
            } else {
                UI::get().show_item(Tooltip::Parent::MONSTER_BOOK,
                                    item_id,
                                    cursorpos);
            }

            return Cursor::State::IDLE;
        }

        if (info_tab_at(cursorpos)) {
            Sound(Sound::Name::BUTTON_CLICK).play();
            set_info_mode(!info_mode_);
            return Cursor::State::IDLE;
        }

        if (const int left_tab = left_tab_at(cursorpos); left_tab >= 0) {
            Sound(Sound::Name::BUTTON_CLICK).play();
            set_info_mode(false);
            set_tier(left_tab);
            return Cursor::State::IDLE;
        }

        if (const int right_tab = right_tab_at(cursorpos);
            right_tab >= 0 && !right_tab_locked(right_tab)) {
            if (right_tab_ != right_tab) {
                Sound(Sound::Name::BUTTON_CLICK).play();
                right_tab_ = right_tab;

                if (right_tab_ == 2) {
                    reset_drops_state();
                }

                refresh_detail();
            }

            return Cursor::State::IDLE;
        }

        if (!info_mode_) {
            if (const int slot = card_slot_at(cursorpos); slot >= 0) {
                const int catalog_index = catalog_at_slot(slot);

                if (catalog_index >= 0 && card_owned(catalog_index)) {
                    if (selected_ != catalog_index) {
                        Sound(Sound::Name::BUTTON_CLICK).play();
                        select_card(catalog_index);
                    }
                }

                return Cursor::State::IDLE;
            }
        }
    } else {
        if (info_tab_at(cursorpos) || left_tab_at(cursorpos) >= 0) {
            return Cursor::State::CAN_CLICK;
        }

        if (const int right_tab = right_tab_at(cursorpos);
            right_tab >= 0 && !right_tab_locked(right_tab)) {
            return Cursor::State::CAN_CLICK;
        }

        if (!info_mode_) {
            if (card_slot_at(cursorpos) >= 0) {
                return Cursor::State::CAN_CLICK;
            }
        }
    }

    return UIDragElement::send_cursor(clicked, cursorpos);
}

void UIMonsterBook::send_scroll(double yoffset) {
    const Point<int16_t> cursor = UI::get().get_cursor_position();

    if (!detail_locked_ && detail_slider_.isenabled()
        && in_right_area(cursor)) {
        UI::get().clear_tooltip(Tooltip::Parent::MONSTER_BOOK);
        detail_slider_.send_scroll(yoffset);
        return;
    }

    if (!info_mode_ && in_grid_area(cursor) && yoffset != 0) {
        const int direction = yoffset < 0 ? 1 : -1;
        const int target = page_ + direction;

        if (target >= 0 && target < page_count()) {
            page_ = target;
            update_buttons();
        }
    }
}

void UIMonsterBook::send_key(int32_t, bool pressed, bool escape) {
    if (!pressed) {
        return;
    }

    if (escape) {
        close();
    }
}

UIElement::Type UIMonsterBook::get_type() const {
    return TYPE;
}

Button::State UIMonsterBook::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::BT_CLOSE: close(); break;
        case Buttons::BT_SEARCH: apply_search(); break;
        case Buttons::BT_PREV:
            if (page_ > 0) {
                page_--;
                update_buttons();
            }

            return page_ > 0 ? Button::State::NORMAL
                             : Button::State::DISABLED;
        case Buttons::BT_NEXT:
            if (page_ + 1 < page_count()) {
                page_++;
                update_buttons();
            }

            return page_ + 1 < page_count() ? Button::State::NORMAL
                                            : Button::State::DISABLED;
        default: break;
    }

    return Button::State::NORMAL;
}

void UIMonsterBook::close() {
    UI::get().clear_tooltip(Tooltip::Parent::MONSTER_BOOK);
    UI::get().remove_textfield();
    search_.set_state(Textfield::State::NORMAL);
    deactivate();
}
}  // namespace ms
