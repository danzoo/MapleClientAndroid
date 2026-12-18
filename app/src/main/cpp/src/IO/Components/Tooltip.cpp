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
#include "Tooltip.h"

#include <imgwz/wz.hpp>

#include <algorithm>

#include "../../Audio/Audio.h"
#include "../../Constants.h"

namespace ms {
    Tooltip::Tooltip() {
        img::node button = img::wz::ui["UIWindow2.img"]["BtBigOrange_68_35"];
        action_plate_ = button["enable"];
        action_pressed_plate_ = button["pressed"];
    }

    void Tooltip::add_action(std::string label,
                             std::function<void()> on_pressed,
                             bool repeatable) {
        Action action;
        action.label = std::move(label);
        action.on_pressed = std::move(on_pressed);
        action.repeatable = repeatable;

        // The box is written when the art goes out, and the art has not gone out yet for this
        // control. Leaving the last one standing would answer a press where nothing can be seen.
        actions_.push_back(std::move(action));
    }

    void Tooltip::clear_actions() {
        actions_.clear();
        touched_index_ = -1;
        hold_ms_ = 0;
        repeat_ms_ = 0;
        hold_fired_ = false;
        flash_index_ = -1;
        flash_ms_ = 0;
    }

    int Tooltip::action_index_at(Point<int16_t> cursorpos) const {
        for (size_t i = 0; i < actions_.size(); i++) {
            const Action &action = actions_[i];

            if (action.on_pressed && action.rect.contains(cursorpos)) {
                return static_cast<int>(i);
            }
        }

        return -1;
    }

    bool Tooltip::action_at(Point<int16_t> cursorpos) const {
        return action_index_at(cursorpos) >= 0;
    }

    bool Tooltip::press_action(Point<int16_t> cursorpos) {
        const int index = action_index_at(cursorpos);

        if (index < 0) {
            return false;
        }

        // A hold that already fired its repeats does not spend one more piece when the finger lifts.
        const bool spent = index == touched_index_ && hold_fired_;

        touched_index_ = -1;
        hold_ms_ = 0;
        repeat_ms_ = 0;
        hold_fired_ = false;
        flash_index_ = static_cast<int16_t>(index);
        flash_ms_ = ACTION_FLASH_MS;

        if (spent) {
            return true;
        }

        Sound(Sound::Name::BUTTON_CLICK).play();

        // A copy, not the list's own: a control may ask for a preview of its own, which writes
        // this list from the front and would take the call being run out from under it. Copied
        // rather than moved so the control is still there for the next press.
        std::function<void()> on_pressed = actions_[index].on_pressed;
        on_pressed();

        return true;
    }

    bool Tooltip::touch_action(Point<int16_t> cursorpos) {
        const int index = action_index_at(cursorpos);

        if (index == touched_index_) {
            return false;
        }

        touched_index_ = static_cast<int16_t>(index);
        hold_ms_ = 0;
        repeat_ms_ = 0;
        hold_fired_ = false;

        return true;
    }

    bool Tooltip::update(bool touch_down, Point<int16_t> cursorpos) {
        bool changed = false;

        if (flash_ms_ > 0) {
            flash_ms_ = flash_ms_ > Constants::TIMESTEP
                            ? static_cast<uint16_t>(flash_ms_ - Constants::TIMESTEP)
                            : 0;

            if (flash_ms_ == 0) {
                flash_index_ = -1;
                changed = true;
            }
        }

        if (touched_index_ < 0) {
            return changed;
        }

        if (!touch_down || action_index_at(cursorpos) != touched_index_) {
            touched_index_ = -1;
            hold_ms_ = 0;
            repeat_ms_ = 0;
            hold_fired_ = false;

            return true;
        }

        Action &action = actions_[touched_index_];
        bool first_fire = false;

        if (hold_ms_ < HOLD_DELAY_MS) {
            hold_ms_ = static_cast<uint16_t>(
                std::min<int>(HOLD_DELAY_MS, hold_ms_ + Constants::TIMESTEP));

            if (hold_ms_ < HOLD_DELAY_MS || !action.repeatable) {
                return changed;
            }

            hold_fired_ = true;
            repeat_ms_ = HOLD_REPEAT_MS;
            first_fire = true;
        } else if (action.repeatable) {
            if (repeat_ms_ > Constants::TIMESTEP) {
                repeat_ms_ = static_cast<uint16_t>(repeat_ms_ - Constants::TIMESTEP);
                return changed;
            }

            repeat_ms_ = HOLD_REPEAT_MS;
        } else {
            return changed;
        }

        // The first repeat is the press arriving while the finger stays down; later ones are just
        // the control firing again and do not play the click over and over.
        if (first_fire) {
            Sound(Sound::Name::BUTTON_CLICK).play();
        }

        // A repeat takes the same safe route as a press: copied, because the control may rebuild
        // the column from inside its callback.
        std::function<void()> on_pressed = action.on_pressed;
        on_pressed();

        return changed;
    }

    int16_t Tooltip::actions_height() const {
        const int16_t count = static_cast<int16_t>(actions_.size());

        if (count == 0) {
            return 0;
        }

        // The controls stand in one row, so the foot room is a single control's height.
        return ACTION_HEIGHT + ACTION_INSET;
    }

    void Tooltip::build_actions(NativeTooltip::List &list,
                                Rectangle<int16_t> interior) const {
        if (actions_.empty() || !action_plate_.is_valid()) {
            return;
        }

        // Each control is the inventory's orange button at the size the archive has it: the
        // rounded corners and outline are what make it read as a button, so it is never stretched
        // to the width or height of the panel.
        const Point<int16_t> size(action_plate_.get_dimensions().x(),
                                  ACTION_HEIGHT);

        // The row stands in the near corner of the foot room, held off both edges it shares with the
        // border art by the same margin the lettering is held back by, so the frame stays visible all
        // the way round it. The controls sit side by side with thumb room between them, right-aligned
        // so the last one added stands exactly where a lone control stood.
        const int16_t count = static_cast<int16_t>(actions_.size());
        const int16_t row_width =
            count * size.x() + (count - 1) * ACTION_ROW_GAP;
        int16_t x = interior.right() - ACTION_INSET - row_width;
        const int16_t y = interior.bottom() - actions_height();

        for (size_t i = 0; i < actions_.size(); i++) {
            Action &action = actions_[i];
            const Point<int16_t> top_left(x, y);

            action.rect = Rectangle<int16_t>(top_left, top_left + size);

            const bool pressed = static_cast<int16_t>(i) == touched_index_
                                 || static_cast<int16_t>(i) == flash_index_;
            const bool use_pressed = pressed && action_pressed_plate_.is_valid();

            list.picture(use_pressed ? action_pressed_plate_ : action_plate_,
                         DrawArgument(top_left, size),
                         use_pressed ? "BtBigOrange_68_35/pressed"
                                     : "BtBigOrange_68_35/enable");

            // The lettering is white with a black shadow, the same pairing the inventory puts on
            // this button, because the orange face is too bright for black ink alone.
            action.text = Text(Text::Font::A15B,
                               Text::Alignment::CENTER,
                               Color::Name::WHITE,
                               action.label,
                               size.x());
            action.shadow = Text(Text::Font::A15B,
                                 Text::Alignment::CENTER,
                                 Color::Name::BLACK,
                                 action.label,
                                 size.x());

            // Centered lettering takes the origin as the middle of the line rather than its start, so
            // the pen is the middle of the plate. The window letters at the baseline, and the ink of
            // these glyphs stands mostly above it, so the word is placed by its real ink box: the box
            // centered in the plate, then the baseline recovered from the top of the box - and then
            // set down by what he asked for, because the box centered is still a word that reads too
            // high on the button's face.
            const Text::VerticalInk ink = action.text.ink_vertical();
            const Point<int16_t> origin(
                top_left.x() + size.x() / 2,
                top_left.y()
                    + (size.y() - (ink.bottom - ink.top)) / 2
                    - ink.top
                    + ACTION_LABEL_DROP);

            list.text(action.shadow, origin + Point<int16_t>(1, 1));
            list.text(action.text, origin);

            x += size.x() + ACTION_ROW_GAP;
        }
    }

    // The two ways a preview can put itself on the screen, for the previews that have not taken one
    // of them over. Text and map previews are a frame and a line or two of lettering and are still
    // drawn by the game's own pass; the item, equipment and skill previews are not, and say so.
    void Tooltip::draw(Point<int16_t> /*cursorpos*/) const {}

    bool Tooltip::build(NativeTooltip::List & /*list*/,
                        Point<int16_t> /*cursorpos*/) const {
        return false;
    }
}  // namespace ms
