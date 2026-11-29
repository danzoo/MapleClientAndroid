#pragma once

#include <array>

#include "../Graphics/Text.h"
#include "../Graphics/Texture.h"
#include "../NativeNpcTalk.h"
#include "Button.h"

namespace ms {
class BigButton : public Button {
public:
    BigButton(const img::node &src, Point<int16_t> position);

    BigButton(const img::node &src,
              Point<int16_t> position,
              Text::Font font,
              Color::Name color,
              const std::string &text);

    BigButton(const img::node &src, int16_t x, int16_t y);

    BigButton(const img::node &src,
              int16_t x,
              int16_t y,
              Text::Font font,
              Color::Name color,
              const std::string &text);

    BigButton(const img::node &src);

    void draw(Point<int16_t> position) const override;

    bool build(NativeNpcTalk::List &list,
               Point<int16_t> parentpos,
               const std::string &asset) const;

    void update() override;

    Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override;

    int16_t width() const override;

    Point<int16_t> origin() const override;

    Cursor::State send_cursor(bool, Point<int16_t>) override {
        return Cursor::State::IDLE;
    }

private:
    std::array<Texture, Button::State::NUM_STATES> textures_;
    Text label_;
    Button::State observed_state_ = Button::State::NORMAL;
    Button::State pressed_previous_state_ = Button::State::NORMAL;
    uint16_t pressed_ms_ = 0;
};
}  // namespace ms
