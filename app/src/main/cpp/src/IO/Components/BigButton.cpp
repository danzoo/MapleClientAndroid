#include "BigButton.h"

#include "../../Constants.h"

namespace ms {
namespace {
constexpr uint16_t PRESSED_DISPLAY_MS = 120;
}
BigButton::BigButton(const img::node &src,
                     Point<int16_t> pos,
                     const std::string &text,
                     Text::Font font,
                     Text::Font outline_font,
                     Color::Name color,
                     Color::Name outline_color) {
    textures_[Button::State::NORMAL] = src["enable"];
    textures_[Button::State::SELECTED] = src["enable"];
    textures_[Button::State::PRESSED] = src["pressed"];
    textures_[Button::State::DISABLED] = src["disabled"];

    active_ = true;
    position_ = pos;
    state_ = Button::State::NORMAL;
    label_ = StrokeOutlinedText(font,
                                outline_font,
                                Text::Alignment::CENTER,
                                color,
                                outline_color);
    label_.change_text(text);
}

BigButton::BigButton(const img::node &src,
                     int16_t x,
                     int16_t y,
                     const std::string &text,
                     Text::Font font,
                     Text::Font outline_font,
                     Color::Name color,
                     Color::Name outline_color) :
    BigButton(src, Point<int16_t>(x, y), text, font, outline_font, color, outline_color) {}

void BigButton::draw(Point<int16_t> parentpos) const {
    if (active_) {
        const Point<int16_t> position = position_ + parentpos;

        textures_[state_].draw(position);

        if (!label_.empty()) {
            const Point<int16_t> label_pos =
                position + Point<int16_t>(textures_[state_].width() / 2, 0);

            label_.draw(label_pos);
        }
    }
}

void BigButton::set_label(const std::string &text) {
    label_.change_text(text);
}

void BigButton::update() {
    if (state_ == Button::State::PRESSED && observed_state_ != Button::State::PRESSED) {
        pressed_previous_state_ = observed_state_;
        pressed_ms_ = PRESSED_DISPLAY_MS;
    } else if (state_ == Button::State::PRESSED) {
        if (pressed_ms_ <= Constants::TIMESTEP) {
            state_ = pressed_previous_state_;
            pressed_ms_ = 0;
        } else {
            pressed_ms_ -= Constants::TIMESTEP;
        }
    }

    observed_state_ = state_;
}

Rectangle<int16_t> BigButton::bounds(Point<int16_t> parentpos) const {
    Point<int16_t> lt = parentpos + position_ - textures_[state_].get_origin();
    Point<int16_t> rb = lt + textures_[state_].get_dimensions();

    return Rectangle<int16_t>(lt, rb);
}

int16_t BigButton::width() const {
    return textures_[state_].width();
}

Point<int16_t> BigButton::origin() const {
    return textures_[state_].get_origin();
}
}  // namespace ms
