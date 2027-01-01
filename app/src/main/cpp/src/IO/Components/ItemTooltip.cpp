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
#include "ItemTooltip.h"

#include <imgwz/wz.hpp>

#include <ctime>
#include <optional>

#include "../../Character/Inventory/Inventory.h"
#include "../../Gameplay/Stage.h"
#include "../Constants.h"
#include "../Data/ItemData.h"
#include "../UIStrings.h"

namespace ms {
namespace {
// Where the three pieces of text start, measured from the left edge of the preview: the name across
// the top, the description clear of the item icon, and the quality line centered under the name.
constexpr int16_t NAME_X = 22;
constexpr int16_t DESC_X = 104;
constexpr int16_t QUALITY_X = 148;

// The icon column is this far in from the left edge of the preview.
constexpr int16_t ICON_X = 14;

// The frame is anchored at its horizontal centre this far from the left edge of the preview, so the
// content edges it leaves can be worked out before anything is placed.
constexpr int16_t FRAME_CENTER_X = 150;

// Vertical gap between the description block and the level-requirement line laid under it.
constexpr int16_t REQLEVEL_GAP = 6;

// Some pet descriptions carry leading/trailing line breaks of their own; left in place they render
// as empty lines and push the pet's numbers further from the text than other pets' do.
std::string trim_line_breaks(const std::string &text) {
    size_t first = 0;
    size_t last = text.size();

    while (first < last) {
        const unsigned char c = static_cast<unsigned char>(text[first]);

        if (c == '\n' || c == '\r' || c == ' ' || c == '\t') {
            ++first;
        } else if (text[first] == '\\' && first + 1 < last
                   && (text[first + 1] == 'n' || text[first + 1] == 'r')) {
            first += 2;
        } else {
            break;
        }
    }

    while (last > first) {
        const unsigned char c = static_cast<unsigned char>(text[last - 1]);

        if (c == '\n' || c == '\r' || c == ' ' || c == '\t') {
            --last;
        } else if (last - first >= 2 && text[last - 2] == '\\'
                   && (text[last - 1] == 'n' || text[last - 1] == 'r')) {
            last -= 2;
        } else {
            break;
        }
    }

    return text.substr(first, last - first);
}

std::string format_local_time(int64_t millis) {
    const std::time_t seconds = static_cast<std::time_t>(millis / 1000);
    std::tm local_time {};
    localtime_r(&seconds, &local_time);
    char buffer[32] = {};

    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local_time)
        == 0) {
        return {};
    }

    return buffer;
}
}  // namespace

// TODO: Add blue dot next to name
ItemTooltip::ItemTooltip() {
    img::node Item = img::wz::ui["UIToolTip.img"]["Item"];
    img::node Frame = Item["Frame2"];
    img::node ItemIcon = Item["ItemIcon"];

    frame_ = Frame;
    cover_ = Frame["cover"];
    base_ = ItemIcon["base"];
    item_cover_ = ItemIcon["cover"];
    type_[true] = ItemIcon["new"];
    type_[false] = ItemIcon["old"];

    item_id_ = 0;
    req_level_ = 0;
    reqlevel_h_ = 0;
    has_petinfo_ = false;
}

bool ItemTooltip::set_item(int32_t iid, int16_t pet_slot) {
    // Whatever control came with the last piece shown belongs to the window that asked for it, not to
    // the piece being asked for now - even the same piece, seen from another window. So it is dropped
    // before anything else, and the window that wants a control hands it over after pointing here.
    clear_actions();

    // A pet's numbers change while its own preview stands (feeding rewrites the cash slot), so the
    // same id is laid out again from the refreshed inventory record instead of reused.
    if (item_id_ == iid && iid / 10000 != 500) {
        return false;
    }

    item_id_ = iid;
    pet_slot_ = pet_slot;

    if (item_id_ == 0) {
        return false;
    }

    const ItemData &idata = ItemData::get(item_id_);

    item_icon_ = idata.get_icon(false);
    untradable_ = idata.is_untradable();
    unique_ = idata.is_unique();

    std::string quality = "";

    if (unique_ && untradable_) {
        quality = UIStrings::Tooltip::QUALITY_UNIQUE_UNTRADABLE;
    } else if (unique_ && !untradable_) {
        quality = UIStrings::Tooltip::QUALITY_UNIQUE;
    } else if (!unique_ && untradable_) {
        quality = UIStrings::Tooltip::QUALITY_UNTRADABLE;
    } else {
        quality = "";
    }

    fill_width_ = 264;

    // The wraps come from the frame's content box, held back from its right edge by the same margin
    // the text is placed off its left. Only the horizontal edges are taken here: the frame's width
    // doesn't change with its height, which is not known until the text exists and the text cannot be
    // laid out before the edges do.
    MapleFrame::Box box = frame_.inner_box(Point<int16_t>(FRAME_CENTER_X, 1),
                                           fill_width_,
                                           1);

    int16_t edge = box.right - Tooltip::TEXT_MARGIN;
    int16_t name_w = edge - NAME_X;
    int16_t desc_w = edge - DESC_X;
    int16_t quality_w = edge - QUALITY_X;

    std::string name_text = idata.get_name();

#ifdef MS_DEBUG_HITBOXES
    // Debug builds only: the id makes it obvious which WZ entry the hovered item resolves to,
    // which matters when several items share a name or an id was remapped. Release builds keep
    // the plain name.
    name_text += "  [ID: " + std::to_string(item_id_) + "]";
#endif

    name_ = Text(Text::Font::A12B,
                 Text::Alignment::LEFT,
                 Color::Name::WHITE,
                 name_text,
                 name_w);
    desc_ = Text(Text::Font::A12M,
                 Text::Alignment::LEFT,
                 Color::Name::WHITE,
                 item_id_ / 10000 == 500 ? trim_line_breaks(idata.get_desc())
                                         : idata.get_desc(),
                 desc_w);
    qual_ = Text(Text::Font::A12M,
                 Text::Alignment::CENTER,
                 Color::Name::ORANGE,
                 quality,
                 quality_w);

    // Ammo and other level-gated consumables carry a reqLevel the server enforces but the item's
    // own description never states, so an under-leveled throwing star otherwise fires for no damage
    // with nothing to explain why. Surface the requirement, red while this character cannot use it.
    req_level_ = idata.get_reqlevel();
    int16_t reqlevel_h = 0;

    if (req_level_ > 0) {
        uint16_t level =
            Stage::get().get_player().get_stats().get_stat(MapleStat::Id::LEVEL);
        Color::Name reqcolor =
            (level < req_level_) ? Color::Name::RED : Color::Name::ORANGE;
        reqlevel_ = Text(Text::Font::A12M,
                         Text::Alignment::LEFT,
                         reqcolor,
                         UIStrings::Tooltip::REQUIRED_LEVEL_PREFIX + std::to_string(req_level_),
                         desc_w);
        reqlevel_h = reqlevel_.height() + REQLEVEL_GAP;
    } else {
        reqlevel_ = Text();
    }

    has_petinfo_ = false;

    if (item_id_ / 10000 == 500) {
        const Inventory &inventory = Stage::get().get_player().get_inventory();
        std::optional<std::reference_wrapper<const Pet>> pet;

        if (pet_slot_ > 0) {
            pet = inventory.get_pet(InventoryType::Id::CASH, pet_slot_);
            if (pet && pet->get().get_item_id() != item_id_) {
                pet.reset();
            }
        } else {
            const uint64_t slotmax =
                inventory.get_slotmax(InventoryType::Id::CASH);

            for (int16_t slot = 1; slot <= slotmax; ++slot) {
                if (inventory.get_item_id(InventoryType::Id::CASH, slot)
                    != item_id_) {
                    continue;
                }

                pet = inventory.get_pet(InventoryType::Id::CASH, slot);
                break;
            }
        }

        if (pet) {
            const Pet &p = pet->get();
            std::string pettext;

            if (p.get_acquired_at() > 0) {
                const std::string when = format_local_time(p.get_acquired_at());

                if (!when.empty()) {
                    const char *label =
                        p.get_acquire_source() == 1
                            ? UIStrings::Tooltip::PET_RYAN_GIFT_LABEL
                            : UIStrings::Tooltip::PET_ACQUIRED_LABEL;
                    pettext = std::string(UIStrings::Tooltip::PET_ACQUIRE_OPEN)
                        + when + " " + label
                        + UIStrings::Tooltip::PET_ACQUIRE_CLOSE + "\n\n";
                }
            }

            if (!p.get_name().empty()) {
                pettext += UIStrings::Tooltip::PET_NAME_PREFIX + p.get_name() + "\n";
            }

            pettext +=
                UIStrings::Tooltip::PET_LEVEL_PREFIX + std::to_string(p.get_level()) + "\n"
                + UIStrings::Tooltip::PET_CLOSENESS_PREFIX + std::to_string(p.get_closeness()) + "\n"
                + UIStrings::Tooltip::PET_FULLNESS_PREFIX + std::to_string(p.get_fullness());

            petinfo_ = Text(Text::Font::A12M,
                            Text::Alignment::LEFT,
                            Color::Name::WHITE,
                            pettext,
                            desc_w);
            has_petinfo_ = true;
        }
    }

    reqlevel_h_ = reqlevel_h;
    int16_t petinfo_h =
        has_petinfo_ ? petinfo_.height() + REQLEVEL_GAP : 0;

    fill_height_ = 83 + name_.height();
    desc_delta_ = desc_.height() + reqlevel_h + petinfo_h - 80;

    if (desc_delta_ > 0) {
        fill_height_ += desc_delta_;
    }

    return true;
}

bool ItemTooltip::build(NativeTooltip::List &list, Point<int16_t> pos) const {
    if (item_id_ == 0) {
        return false;
    }

    // The preview is part of the interface, so it has to be kept inside the interface's screen; the
    // same clamp the pass that used to draw it worked out, because the preview is placed against the
    // finger that opened it and has to come back inside when the finger is near an edge.
    int16_t max_width = Constants::Constants::get().get_ui_viewwidth();
    int16_t max_height = Constants::Constants::get().get_ui_viewheight();
    // The controls a preview carries are set into the foot of the frame, so the frame is grown to
    // make room for them and that room counts towards what has to be kept on the screen.
    int16_t action_height = actions_height();
    int16_t cur_width = pos.x() + fill_width_ + 32;
    int16_t cur_height = pos.y() + fill_height_ + 40 + action_height;

    int16_t adj_x = cur_width - max_width;
    int16_t adj_y = cur_height - max_height;

    int16_t adj_d = desc_delta_ > 0 ? desc_delta_ : 0;
    int16_t adj_t = (untradable_ || unique_) ? 19 : 0;

    if (adj_x > 0) {
        pos.shift_x(adj_x * -1);
    }

    if (adj_y > 0) {
        pos.shift_y(adj_y * -1);
    }

    // The frame is kept at its top edge and grown downwards, the same way a longer description grows
    // it, so the room handed to the control is room the lettering never had.
    Point<int16_t> anchor = pos + Point<int16_t>(FRAME_CENTER_X,
                                                 118 + adj_d + adj_t
                                                     + action_height);

    frame_.build(list, anchor, fill_width_,
                 fill_height_ + adj_t + action_height, "Frame2");

    MapleFrame::Box box = frame_.inner_box(anchor,
                                           fill_width_,
                                           fill_height_ + adj_t + action_height);

    list.picture(cover_, DrawArgument(pos + Point<int16_t>(4, 4)), "Frame2/cover");
    list.text(name_, pos + Point<int16_t>(NAME_X, 8));

    if (untradable_ || unique_) {
        list.text(qual_, pos + Point<int16_t>(QUALITY_X, 27));
    }

    pos.shift(ICON_X, 18 + name_.height() + adj_t);

    list.picture(base_, DrawArgument(pos), "ItemIcon/base");
    list.picture(type_[true], DrawArgument(pos), "ItemIcon/new");
    list.icon(item_icon_, DrawArgument(pos + Point<int16_t>(8, 72), 2.0f, 2.0f));
    list.picture(item_cover_, DrawArgument(pos), "ItemIcon/cover");
    list.text(desc_, pos + Point<int16_t>(DESC_X - ICON_X, -6));

    if (req_level_ > 0) {
        list.text(reqlevel_,
                  pos + Point<int16_t>(DESC_X - ICON_X,
                                       -6 + desc_.height() + REQLEVEL_GAP));
    }

    if (has_petinfo_) {
        const int16_t pet_y = -6 + desc_.height()
            + (reqlevel_h_ > 0 ? reqlevel_h_ : REQLEVEL_GAP);
        list.text(petinfo_,
                  pos + Point<int16_t>(DESC_X - ICON_X, pet_y));
    }

    build_actions(list,
                  Rectangle<int16_t>(Point<int16_t>(box.left, box.top),
                                     Point<int16_t>(box.right, box.bottom)));

    return true;
}
}  // namespace ms