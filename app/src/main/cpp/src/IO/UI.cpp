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
#include "UI.h"

#include <optional>
#include <utility>

#include "../Constants.h"
#include "../Character/QuestAlarm.h"
#include "../Gameplay/Party.h"
#include "../Gameplay/Stage.h"
#include "../Graphics/GraphicsGL.h"
#include "../Graphics/UIRenderer.h"
#include "../Timer.h"
#include "../../Audio/Audio.h"
#include "../../Configuration.h"
#include "Cursor.h"
#include "GamepadConfig.h"
#include "KeyAction.h"
#include "KeyType.h"
#include "NativeChat.h"
#include "NativeInput.h"
#include "OptionalCreator.h"
#include "QuickSlots.h"
#include "UIStateGame.h"
#include "UIStateLogin.h"
#include "UITypes/UIChannel.h"
#include "UITypes/UIChat.h"
#include "UITypes/UIJoypad.h"
#include "UITypes/UINpcTalk.h"
#include "UITypes/UIOptionMenu.h"
#include "UITypes/UIQuit.h"
#include "UITypes/UIShop.h"
#include "UITypes/UIStatusBar.h"
#include "UITypes/UIWorldMap.h"
#include "UIWorldSelect.h"
#include "VirtualGamepad.h"
#include "Window.h"
#include "../Net/PacketProcessor.h"

namespace ms {
    namespace {
        constexpr auto DIRECTION_TAP_HOLD = std::chrono::milliseconds(240);

        bool is_direction_action(const Keyboard::Mapping &mapping) {
            if (mapping.type != KeyType::Id::ACTION) {
                return false;
            }

            return mapping.action == KeyAction::Id::LEFT
                   || mapping.action == KeyAction::Id::RIGHT
                   || mapping.action == KeyAction::Id::UP
                   || mapping.action == KeyAction::Id::DOWN;
        }
    }  // namespace

    UI::UI() :
            state_(std::make_unique<UIStateNull>()),
            enabled_(true),
            quitted_(false),
            caps_lock_enabled_(false) {
    }

    void UI::init() {
        change_state(State::LOGIN);
    }

    void UI::draw(float alpha) const {
        // Everything queued from here on belongs to the interface, so it is drawn against a screen
        // UI_SCALE smaller than the view and magnified onto the frame. That is what makes the
        // windows, buttons and text bigger without the map changing size.
        UIRenderer::get().begin();
        state_->draw(alpha, cursor_.get_position());
        scrolling_notice_.draw(alpha);
        UIRenderer::get().end();
    }

    void UI::update() {
        const auto now = std::chrono::steady_clock::now();

        if (pending_key_release_ >= 0 && now >= pending_key_release_at_) {
            const int32_t keycode = pending_key_release_;
            pending_key_release_ = -1;
            send_key(keycode, false);
        }

        if (pending_binding_release_ && now >= pending_binding_release_at_) {
            const Keyboard::Mapping mapping = *pending_binding_release_;
            pending_binding_release_.reset();
            const bool escape = mapping.action == KeyAction::Id::ESCAPE;
            state_->send_key(mapping.type, mapping.action, false, escape);
        }

        state_->update();
        scrolling_notice_.update();

        if (focused_text_field_ && NativeInput::active()) {
            std::string text;

            if (NativeInput::take_text(text)) {
                focused_text_field_->get().change_text(text);
            }

            if (NativeInput::take_enter()) {
                focused_text_field_->get().send_key(KeyType::Id::ACTION,
                                                    KeyAction::Id::RETURN,
                                                    true);
            }
        }
    }

    void UI::enable() {
        enabled_ = true;
    }

    void UI::disable() {
        enabled_ = false;
    }

    void UI::change_state(State id) {
        pending_key_release_ = -1;
        pending_binding_release_.reset();
        // The outgoing state owns every window about to be destroyed, including whichever text
        // field still holds the keyboard focus; drop the reference before the old state goes or
        // the next keystroke lands in freed memory.
        remove_textfield();

        switch (id) {
            case State::LOGIN:
                // The next character to enter the game gets one first-open centering per window
                // again. Coming back here is what marks a new login; a warp rebuilds the interface
                // without passing through this state.
                first_open_claimed_.clear();
                Party::get().reset();
                NativeChat::set_online_members(NativeChat::PARTY, {});
                VirtualGamepad::get().reset();

                // Every login screen lays itself out inside 800x600, so make that the picture the
                // screen is scaled from instead of leaving it in the corner of the game resolution.
                // Nothing of the login is drawn as world, only as interface, and the interface is
                // magnified by UI_SCALE on the way to the frame - so the view it fills has to be
                // that much bigger than the art, or the screens would hang off the bottom right.
                Constants::Constants::get().set_viewwidth(
                        static_cast<int16_t>(Constants::LOGIN_WIDTH *
                                             Constants::UI_SCALE));
                Constants::Constants::get().set_viewheight(
                        static_cast<int16_t>(Constants::LOGIN_HEIGHT *
                                             Constants::UI_SCALE));
                state_ = std::make_unique<UIStateLogin>();
                break;
            case State::GAME:
                VirtualGamepad::get().select_character(
                        Stage::get().get_player().get_cid());
                if (auto worldselect = UI::get().get_element<UIWorldSelect>()) {
                    uint8_t count =
                        worldselect->get().get_channel_count(
                                Stage::get().get_player().get_world_id());

                    if (count > 0) {
                        channel_count_ = count;
                    }
                }
                state_ = std::make_unique<UIStateGame>(channel_count_);
                break;
        }
    }

    void UI::return_to_login() {
        Window::get().fadeout(Constants::SCREEN_FADE_MS, []() {
            GraphicsGL::get().clear();

            UI::get().change_state(State::LOGIN);
            UI::get().set_scrollnotice("", 0);
            PacketProcessor::get().reconnect();

            UI::get().enable();
            Timer::get().start();
            GraphicsGL::get().unlock();
        });

        GraphicsGL::get().lock();
        Stage::get().clear();
        Timer::get().start();
    }

    bool UI::claim_first_open(UIElement::Type type) {
        if (type <= UIElement::Type::NONE || type >= UIElement::Type::NUM_TYPES) {
            return false;
        }

        if (first_open_claimed_[type]) {
            return false;
        }

        first_open_claimed_[type] = true;
        return true;
    }

    void UI::quit() {
        quitted_ = true;
    }

    bool UI::not_quitted() const {
        return !quitted_;
    }

    void UI::send_cursor(Point<int16_t> cursorpos, Cursor::State cursorstate) {
        if (Window::get().is_loading()) {
            cursor_.set_state(Cursor::State::IDLE);
            cursor_.set_position(cursorpos);
            return;
        }

        Cursor::State nextstate = state_->send_cursor(cursorstate, cursorpos);
        cursor_.set_state(nextstate);
        cursor_.set_position(cursorpos);
    }

    void UI::send_focus(bool focused) {
        if (focused) {
            Sound::resume();

            // The window gained input focus
            uint8_t sfxvolume = Setting<SFXVolume>::get().load();
            Sound::set_sfxvolume(sfxvolume);

            uint8_t bgmvolume = Setting<BGMVolume>::get().load();
            Music::set_bgmvolume(bgmvolume);
        } else {
            // The window lost input focus
            Sound::set_sfxvolume(0);
            Music::set_bgmvolume(0);
            Sound::pause();
        }
    }

    void UI::send_scroll(double yoffset) {
        if (!Window::get().is_loading()) {
            state_->send_scroll(yoffset);
        }
    }

    void UI::send_pinch(Point<int16_t> focus, float scale, Point<int16_t> delta) {
        if (!Window::get().is_loading()) {
            state_->send_pinch(focus, scale, delta);
        }
    }

    void UI::send_close() {
        state_->send_close();
    }

    void UI::send_cursor(bool pressed) {
        if (Window::get().is_loading()) {
            return;
        }

        Cursor::State cursorstate =
                (pressed && enabled_) ? Cursor::State::CLICKING : Cursor::State::IDLE;
        Point<int16_t> cursorpos = cursor_.get_position();
        send_cursor(cursorpos, cursorstate);

        if (focused_text_field_ && pressed) {
            Cursor::State tstate =
                    focused_text_field_->get().send_cursor(cursorpos, pressed);

            switch (tstate) {
                case Cursor::State::IDLE:
                    NativeInput::close();
                    focused_text_field_ = {};
                    break;
            }
        }
    }

    void UI::send_cursor(Point<int16_t> pos) {
        send_cursor(pos, cursor_.get_state());
    }

    Point<int16_t> UI::get_cursor_position() const {
        return cursor_.get_position();
    }

    Cursor::State UI::get_cursor_state() const {
        return cursor_.get_state();
    }

    bool UI::cursor_in_drag_area() {
        return state_->cursor_in_drag_area(cursor_.get_position());
    }

    void UI::rightclick() {
        if (Window::get().is_loading()) {
            return;
        }
        Point<int16_t> pos = cursor_.get_position();
        state_->rightclick(pos);
    }

    void UI::doubleclick() {
        if (Window::get().is_loading()) {
            return;
        }
        Point<int16_t> pos = cursor_.get_position();
        state_->doubleclick(pos);
    }

    void UI::send_key(int32_t keycode, bool pressed) {
        if (Window::get().is_loading()) {
            is_key_down_[keycode] = pressed;
            return;
        }

        if (is_key_down_[keyboard_.capslock_code()]) {
            caps_lock_enabled_ = !caps_lock_enabled_;
        }

        if (focused_text_field_) {
            bool ctrl = is_key_down_[keyboard_.left_ctrl_code()]
                        || is_key_down_[keyboard_.right_ctrl_code()];

            if (ctrl) {
                if (!pressed) {
                    KeyAction::Id action = keyboard_.get_ctrl_action(keycode);

                    switch (action) {
                        case KeyAction::Id::COPY:
                            Window::get().set_clipboard(
                                    focused_text_field_->get().get_text());
                            break;
                        case KeyAction::Id::PASTE:
                            focused_text_field_->get().add_string(
                                    Window::get().get_clipboard());
                            break;
                    }
                }
            } else {
                bool shift = is_key_down_[keyboard_.left_shift_code()]
                             || is_key_down_[keyboard_.right_shift_code()]
                             || caps_lock_enabled_;
                Keyboard::Mapping mapping =
                        keyboard_.get_text_mapping(keycode, shift);
                if (mapping.type != KeyType::Id::TEXT) {
                    focused_text_field_->get().send_key(mapping.type,
                                                        mapping.action,
                                                        pressed);
                }
            }
        } else {
            Keyboard::Mapping mapping = keyboard_.get_mapping(keycode);

            bool sent = false;
            std::list<UIElement::Type> types;

            // Escape, Enter, Tab and the arrows do more than carry a mapping: they close, confirm
            // and move focus between windows. A controller slot is dispatched under a code of its
            // own, so those behaviours follow the binding rather than the code that produced it -
            // a slot bound to the same action a keyboard key has is handled the same way.
            auto bound_to = [&mapping](KeyAction::Id action) {
                return mapping.type != KeyType::Id::NONE && mapping.action == action;
            };

            bool escape = keycode == GLFMKeyCodeEscape
                          || bound_to(KeyAction::Id::ESCAPE);
            bool tab = keycode == GLFMKeyCodeTab || bound_to(KeyAction::Id::TAB);
            bool enter = keycode == GLFMKeyCodeEnter || keycode == GLFMKeyCodeNumpadEnter
                         || bound_to(KeyAction::Id::RETURN);
            bool arrows = bound_to(KeyAction::Id::UP) || bound_to(KeyAction::Id::DOWN)
                          || bound_to(KeyAction::Id::LEFT)
                          || bound_to(KeyAction::Id::RIGHT);

            // Letting a direction go has to reach the character even while a window owns the
            // keyboard. The player keeps its own record of which directions are held and drives from
            // it every tick, so a release swallowed by one of the branches below leaves him running
            // until that key is pressed and released again with nothing on the screen.
            const bool direction_release = arrows && !pressed;

            auto statusbar = UI::get().get_element<UIStatusBar>();
            auto channel = UI::get().get_element<UIChannel>();
            auto worldmap = UI::get().get_element<UIWorldMap>();
            auto optionmenu = UI::get().get_element<UIOptionMenu>();
            auto shop = UI::get().get_element<UIShop>();
            auto joypad = UI::get().get_element<UIJoypad>();
            auto rank = UI::get().get_element<UIRank>();
            auto quit = UI::get().get_element<UIQuit>();
            auto npctalk = UI::get().get_element<UINpcTalk>();
            // auto report = UI::get().get_element<UIReport>();
            // auto whisper = UI::get().get_element<UIWhisper>();

            if (npctalk && npctalk->get().is_active()) {
                npctalk->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (statusbar && statusbar->get().is_menu_active()) {
                statusbar->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (channel && channel->get().is_active()
                       && mapping.action != KeyAction::Id::CHANGE_CHANNEL) {
                channel->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (worldmap && worldmap->get().is_active()
                       && mapping.action != KeyAction::Id::WORLD_MAP) {
                worldmap->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (optionmenu && optionmenu->get().is_active()) {
                optionmenu->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (shop && shop->get().is_active()) {
                shop->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (joypad && joypad->get().is_active()) {
                joypad->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (rank && rank->get().is_active()) {
                rank->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else if (quit && quit->get().is_active()) {
                quit->get().send_key(mapping.action, pressed, escape);
                sent = true;
            } else {
                // All
                if (escape || tab || enter || arrows) {
                    // Login
                    types.emplace_back(UIElement::Type::WORLD_SELECT);
                    types.emplace_back(UIElement::Type::CHAR_SELECT);
                    types.emplace_back(
                            UIElement::Type::CLASS_CREATION);  // No tab (No arrows,
                    // but
                    // shouldn't send else
                    // where)
                    types.emplace_back(
                            UIElement::Type::LOGIN_NOTICE);  // No tab (No arrows,
                    // but
                    // shouldn't send else
                    // where)
                    types.emplace_back(
                            UIElement::Type::LOGIN_NOTICE_CONFIRM);  // No tab (No
                    // arrows, but
                    // shouldn't
                    //  send
                    // else where)
                    types.emplace_back(
                            UIElement::Type::LOGIN_WAIT);  // No tab (No arrows, but
                    // shouldn't send else
                    //    where)
                }

                if (escape) {
                    // Login
                    types.emplace_back(UIElement::Type::SOFT_KEYBOARD);

                    // Game
                    types.emplace_back(UIElement::Type::NOTICE);
                    types.emplace_back(UIElement::Type::CHAT);
                    types.emplace_back(UIElement::Type::EVENT);
                    types.emplace_back(UIElement::Type::BOOK);
                    types.emplace_back(UIElement::Type::MONSTER_BOOK);
                    types.emplace_back(UIElement::Type::STATS_INFO);
                    types.emplace_back(UIElement::Type::ITEM_INVENTORY);
                    types.emplace_back(UIElement::Type::EQUIP_INVENTORY);
                    types.emplace_back(UIElement::Type::SKILL_BOOK);
                    types.emplace_back(UIElement::Type::QUEST_LOG);
                    types.emplace_back(UIElement::Type::USER_LIST);
                    types.emplace_back(UIElement::Type::NPC_TALK);
                    types.emplace_back(UIElement::Type::CHAR_INFO);
                    types.emplace_back(UIElement::Type::SYSTEM_BUTTON);
                } else if (enter) {
                    // Login
                    types.emplace_back(UIElement::Type::SOFT_KEYBOARD);

                    // Game
                    types.emplace_back(UIElement::Type::NOTICE);
                } else if (tab) {
                    // Game
                    types.emplace_back(UIElement::Type::ITEM_INVENTORY);
                    types.emplace_back(UIElement::Type::EQUIP_INVENTORY);
                    types.emplace_back(UIElement::Type::SKILL_BOOK);
                    types.emplace_back(UIElement::Type::QUEST_LOG);
                    types.emplace_back(UIElement::Type::USER_LIST);
                }

                if (!types.empty()) {
                    auto *element = state_->get_front(types);

                    if (element && element != nullptr) {
                        element->send_key(mapping.action, pressed, escape);
                        sent = true;
                    }
                }
                // TODO: (rich) fix
            }

            if (!sent || direction_release) {
                state_->send_key(mapping.type, mapping.action, pressed, escape);
            }
        }

        is_key_down_[keycode] = pressed;
    }

    void UI::tap_key(int32_t keycode) {
        if (Window::get().is_loading()) {
            return;
        }

        if (pending_key_release_ >= 0) {
            const int32_t previous = pending_key_release_;
            pending_key_release_ = -1;
            send_key(previous, false);
        }

        const Keyboard::Mapping mapping = keyboard_.get_mapping(keycode);
        if (!is_direction_action(mapping)) {
            send_key(keycode, true);
            send_key(keycode, false);
            return;
        }

        pending_key_release_ = keycode;
        pending_key_release_at_ = std::chrono::steady_clock::now()
                                  + DIRECTION_TAP_HOLD;
        send_key(keycode, true);
    }

    void UI::send_key(uint32_t unicode) {
        if (Window::get().is_loading()) {
            return;
        }

        if (focused_text_field_) {
            focused_text_field_->get().send_key(KeyType::Id::TEXT, unicode, true);
        }

        is_key_down_[unicode] = true;  // maybe remove
    }

    void UI::set_scrollnotice(const std::string &notice, uint32_t duration_ms) {
        scrolling_notice_.set_notice(notice, duration_ms);

        // A banner scrolls past once and is gone, so the same text is filed under the notices where it
        // can be read again. Posted rather than copied: the native window is not there at all outside
        // the game, and posting to nothing is a no-op.
        NativeChat::send_line(notice, NativeChat::YELLOW, NativeChat::NOTICE);
    }

    void UI::focus_textfield(Textfield *tofocus) {
        NativeInput::close();

        if (focused_text_field_) {
            focused_text_field_->get().set_state(Textfield::State::NORMAL);
        }

        if (tofocus) {
            focused_text_field_ = *tofocus;
        } else {
            focused_text_field_ = {};
        }
    }

    void UI::remove_textfield() {
        NativeInput::close();

        if (focused_text_field_) {
            focused_text_field_->get().set_state(Textfield::State::NORMAL);
        }

        focused_text_field_ = {};
    }

    void UI::drag_icon(Icon *icon) {
        state_->drag_icon(icon);
    }

    void UI::cancel_drag() {
        state_->cancel_drag();
    }

    void UI::add_keymapping(uint8_t no, uint8_t type, int32_t action) {
        // The controller's slots and the on-screen pad's own layout/style/settings rows ride in
        // the same positional packet, above every key Keytable knows about, and each lives in its
        // own live table rather than in the keyboard. Their action words are packed fields, not
        // KeyActions, so they must be routed before the cash-shop filter below reads an action as
        // one. The quest alarm's rows sit right after the pad's block.
        if (QuestAlarm::owns_keymap_row(no)) {
            QuestAlarm::assign_key(no, type, action);
            return;
        }

        if (VirtualGamepad::owns_keymap_row(no)) {
            VirtualGamepad::get().assign_key(no, type, action);
            return;
        }

        if (GamepadConfig::owns_keymap_row(no)) {
            GamepadConfig::get().assign_slot(no, type, action);
            return;
        }

        // The cash shop is gone; a stored binding that still points at it is dropped rather than
        // left to show up as an icon-less key in the editors.
        if (action == KeyAction::Id::CASHSHOP) {
            return;
        }

        // Rows 91 and 92 are the server's dedicated auto HP/MP potion bindings. They have no
        // physical key, so keep them in the maple-key table only instead of folding them onto
        // Keytable[91/92] (which both resolve to 0 and would overwrite each other).
        if (no == 91 || no == 92) {
            keyboard_.set_autopot(no, type == KeyType::Id::AUTOPOT ? action : 0);
            return;
        }

        // The quick-slot bar's 32 cells ride in it too, and a zero among them is a cell this
        // character has no row for, so the cell's own default is what gets written down. Writing it
        // here instead of where the bar draws is what lets a binding made in the bar replace the
        // default outright, and lets the bar and the two editors read one table as usual.
        if (no >= QuickSlots::VIRTUAL_BASE
            && no < QuickSlots::VIRTUAL_BASE + QuickSlots::LENGTH && type == 0) {
            const Keyboard::Mapping fallback = QuickSlots::default_mapping(
                static_cast<int16_t>(no - QuickSlots::VIRTUAL_BASE));

            if (fallback.type != KeyType::Id::NONE) {
                keyboard_.assign(no,
                                 static_cast<uint8_t>(fallback.type),
                                 fallback.action);
            }

            return;
        }

        keyboard_.assign(no, type, action);
    }

    void UI::clear_tooltip(Tooltip::Parent parent) {
        state_->clear_tooltip(parent);
    }

    void UI::clear_tooltip() {
        state_->clear_tooltip();
    }

    bool UI::has_tooltip(Tooltip::Parent parent) {
        return state_->has_tooltip(parent);
    }

    bool UI::tooltip_action_at(Point<int16_t> pos) {
        return state_->tooltip_action_at(pos);
    }

    void UI::show_equip(Tooltip::Parent parent,
                        int16_t slot,
                        Point<int16_t> anchor,
                        InventoryType::Id type) {
        Sound(Sound::Name::TOOLTIP).play();
        state_->show_equip(parent, slot, anchor, type);
    }

    void UI::show_item(Tooltip::Parent parent,
                       int32_t item_id,
                       Point<int16_t> anchor,
                       int16_t pet_slot) {
        Sound(Sound::Name::TOOLTIP).play();
        state_->show_item(parent, item_id, anchor, pet_slot);
    }

    void UI::show_goods(Tooltip::Parent parent,
                        int32_t item_id,
                        Point<int16_t> anchor) {
        Sound(Sound::Name::TOOLTIP).play();
        state_->show_goods(parent, item_id, anchor);
    }

    void UI::add_tooltip_action(std::string label,
                                std::function<void()> on_pressed,
                                bool repeatable) {
        state_->add_tooltip_action(std::move(label), std::move(on_pressed), repeatable);
    }

    void UI::show_skill(Tooltip::Parent parent,
                        int32_t skill_id,
                        int32_t level,
                        int32_t masterlevel,
                        int64_t expiration,
                        Point<int16_t> anchor) {
        Sound(Sound::Name::TOOLTIP).play();
        state_->show_skill(parent, skill_id, level, masterlevel, expiration,
                           anchor);
    }

    void UI::show_text(Tooltip::Parent parent,
                       std::string text,
                       Point<int16_t> anchor) {
        state_->show_text(parent, std::move(text), anchor);
    }

    void UI::show_map(Tooltip::Parent parent,
                      std::string name,
                      std::string description,
                      int32_t mapid,
                      bool bolded,
                      Point<int16_t> anchor) {
        state_->show_map(parent,
                         std::move(name),
                         std::move(description),
                         mapid,
                         bolded,
                         anchor);
    }

    void UI::send_action(KeyAction::Id action) {
        if (!Window::get().is_loading()) {
            state_->send_key(KeyType::Id::MENU, action, true, false);
        }
    }

    void UI::send_binding(const Keyboard::Mapping &mapping) {
        if (Window::get().is_loading() || mapping.type == KeyType::Id::NONE) {
            return;
        }

        if (is_direction_action(mapping)) {
            if (pending_binding_release_) {
                const Keyboard::Mapping previous = *pending_binding_release_;
                pending_binding_release_.reset();
                state_->send_key(previous.type, previous.action, false, false);
            }

            pending_binding_release_ = mapping;
            pending_binding_release_at_ = std::chrono::steady_clock::now()
                                          + DIRECTION_TAP_HOLD;
            state_->send_key(mapping.type, mapping.action, true, false);
            return;
        }

        const bool escape = mapping.action == KeyAction::Id::ESCAPE;

        state_->send_key(mapping.type, mapping.action, true, escape);
        state_->send_key(mapping.type, mapping.action, false, escape);
    }

    bool UI::is_modal_active() {
        auto active = [](auto element) {
            return element && element->get().is_active();
        };

        if (auto statusbar = get_element<UIStatusBar>()) {
            if (statusbar->get().is_menu_active()) {
                return true;
            }
        }

        return active(get_element<UINpcTalk>())
               || active(get_element<UIChannel>())
               || active(get_element<UIWorldMap>())
               || active(get_element<UIOptionMenu>())
               || active(get_element<UIShop>())
               || active(get_element<UIJoypad>())
               || active(get_element<UIRank>())
               || active(get_element<UIQuit>());
    }

    Keyboard &UI::get_keyboard() {
        return keyboard_;
    }

    void UI::remove(UIElement::Type type) {
        NativeInput::close();
        focused_text_field_ = {};
        state_->remove(type);
    }

    std::type_info const& UI::get_state_type() {
        if (state_) {
            return typeid(*state_);
        } else {
            return typeid(void); // Indicate that state_ is pointing to nullptr
        }
    }
}  // namespace ms