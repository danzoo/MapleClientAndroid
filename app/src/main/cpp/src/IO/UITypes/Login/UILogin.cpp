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
#include "UILogin.h"

#include <functional>

#include <imgwz/wz.hpp>

#include "../../Audio/Audio.h"
#include "../../Configuration.h"
#include "../../Net/PacketProcessor.h"
#include "../../Net/Packets/LoginPackets.h"
#include "../NativeLogin.h"
#include "../UI.h"
#include "../UIStrings.h"
#include "UILoginNotice.h"
#include "UILoginWait.h"

namespace ms {
namespace {
auto fn_login_start = []() { LoginStartPacket().dispatch(); };

auto fn_login = []<typename... T>(T && ...args) {
    LoginPacket(std::forward<T>(args)...).dispatch();
};
}  // namespace

UILogin::UILogin() {
    fn_login_start();

    Music("BgmUI.img/Title").play();

    std::string version_text = Configuration::get().get_version();
    version_ = Text(Text::Font::A11M,
                    Text::Alignment::LEFT,
                    Color::Name::LEMONGRASS,
                    UIStrings::Version::PREFIX + version_text);

    img::node map = img::wz::map001["Back"]["login.img"];
    img::node back = map["back"];
    img::node ani = map["ani"];
    img::node common = img::wz::ui["Login.img"]["Common"];
    img::node prettyLogo = img::wz::mapPretty["Back"]["login.img"]["ani"]["16"];

    // The picture behind the form and the screen's frame stay on the interface. Only the input
    // window itself was replaced by an android view, so these are still drawn by this element.
    sprites_backdrop_.emplace_back(back["11"], Point<int16_t>(400, 300));
    sprites_backdrop_.emplace_back(ani["17"], Point<int16_t>(129, 283));
    sprites_backdrop_.emplace_back(ani["18"], Point<int16_t>(306, 252));
    sprites_backdrop_.emplace_back(ani["19"], Point<int16_t>(379, 207));
    sprites_backdrop_.emplace_back(back["35"], Point<int16_t>(399, 260));
    sprites_backdrop_.emplace_back(prettyLogo, Point<int16_t>(394, 173));
    sprites_backdrop_.emplace_back(common["frame"], Point<int16_t>(400, 300));

    NativeLogin::activate();

    if (Configuration::get().get_auto_login()) {
        UI::get().emplace<UILoginWait>([]() {});

        auto loginwait = UI::get().get_element<UILoginWait>();

        if (loginwait && loginwait->get().is_active()) {
            fn_login(Configuration::get().get_auto_acc(),
                     Configuration::get().get_auto_pass());
        }
    }
}

UILogin::~UILogin() {
    NativeLogin::deactivate();
}

void UILogin::draw(float alpha) const {
    for (const Sprite &sprite : sprites_backdrop_) {
        sprite.draw(Point<int16_t>(0, 0), alpha);
    }

    version_.draw(Point<int16_t>(707, 1));
}

void UILogin::update() {
    UIElement::update();

    for (auto &sprite : sprites_backdrop_) {
        sprite.update();
    }

    NativeLogin::update();

    if (!NativeLogin::pending()) {
        return;
    }

    std::string account_text;
    std::string password_text;

    if (NativeLogin::take(account_text, password_text)) {
        login(account_text, password_text);
    }
}

void UILogin::login(const std::string &account_text, const std::string &password_text) {
    // The notice and the wait window are drawn into the game surface, so the platform form steps
    // aside until the notice is dismissed.
    NativeLogin::set_active(false);

    std::function<void()> okhandler = []() { NativeLogin::set_active(true); };

    if (account_text.empty()) {
        UI::get().emplace<UILoginNotice>(UILoginNotice::Message::NOT_REGISTERED,
                                         okhandler);
        return;
    }

    if (password_text.length() <= 4) {
        UI::get().emplace<UILoginNotice>(UILoginNotice::Message::WRONG_PASSWORD,
                                         okhandler);
        return;
    }

    // Pressing login is the user asking for a session, so it is also the point where a connection
    // that already gave up gets asked for again.
    if (PacketProcessor::get().connect_failed()) {
        PacketProcessor::get().reconnect();
        fn_login_start();
    }

    UI::get().emplace<UILoginWait>(okhandler);

    auto loginwait = UI::get().get_element<UILoginWait>();

    if (loginwait && loginwait->get().is_active()) {
        fn_login(account_text, password_text);
    }
}

UIElement::Type UILogin::get_type() const {
    return TYPE;
}
}  // namespace ms
