#pragma once

#include <array>
#include <string>

#include "../Graphics/SpecialText.h"
#include "../Graphics/Text.h"
#include "../Graphics/Texture.h"
#include "Button.h"

namespace ms {
class BigButton : public Button {
public:
    static constexpr Text::Font DEFAULT_FONT = Text::Font::A11M;
    static constexpr Text::Font DEFAULT_OUTLINE_FONT = Text::Font::A11M_OUTLINE;

    BigButton(const img::node &src,
              Point<int16_t> position,
              const std::string &text = "",
              Text::Font font = DEFAULT_FONT,
              Text::Font outline_font = DEFAULT_OUTLINE_FONT,
              Color::Name color = Color::Name::WHITE,
              Color::Name outline_color = Color::Name::BLACK);

    BigButton(const img::node &src,
              int16_t x,
              int16_t y,
              const std::string &text = "",
              Text::Font font = DEFAULT_FONT,
              Text::Font outline_font = DEFAULT_OUTLINE_FONT,
              Color::Name color = Color::Name::WHITE,
              Color::Name outline_color = Color::Name::BLACK);

    BigButton(const img::node &src);

    void draw(Point<int16_t> position) const override;

    void set_label(const std::string &text);

    void update() override;

    Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override;

    int16_t width() const override;

    Point<int16_t> origin() const override;

    Cursor::State send_cursor(bool, Point<int16_t>) override {
        return Cursor::State::IDLE;
    }

private:
    std::array<Texture, Button::State::NUM_STATES> textures_;
    StrokeOutlinedText label_;
    Button::State observed_state_ = Button::State::NORMAL;
    Button::State pressed_previous_state_ = Button::State::NORMAL;
    uint16_t pressed_ms_ = 0;
};
}  // namespace ms
