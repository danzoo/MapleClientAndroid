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
#include <vector>

#include "../../Graphics/Sprite.h"
#include "../../Graphics/Text.h"
#include "../UIElement.h"

namespace ms {
class UILogin : public UIElement {
public:
    static constexpr Type TYPE = UIElement::Type::LOGIN;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;

    UILogin();

    ~UILogin() override;

    void draw(float alpha) const override;

    void update() override;

    UIElement::Type get_type() const override;

private:
    // The picture behind the form and the screen's own frame stay on the interface; only the input
    // window itself moved to an android view, so they are still drawn here by hand.
    std::vector<Sprite> sprites_backdrop_;
    Text version_;

    void login(const std::string &account_text, const std::string &password_text);
};
}  // namespace ms
