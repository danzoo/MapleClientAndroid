#pragma once

#include <array>
#include <cstdint>

#include "../Graphics/Text.h"
#include "../Graphics/Texture.h"
#include "../UIDragElement.h"

namespace ms {
class UIPartyHP : public UIDragElement<PosPARTYHP> {
public:
    static constexpr Type TYPE = UIElement::Type::PARTY_HP;
    static constexpr bool FOCUSED = false;
    static constexpr bool TOGGLED = false;

    UIPartyHP();

    void draw(float inter) const override;

    void update() override;

    bool is_in_range(Point<int16_t> cursorpos) const override;

    UIElement::Type get_type() const override;

private:
    bool is_in_drag_range(Point<int16_t> cursorpos) const override;

    static constexpr int16_t WIDTH = 244;
    static constexpr int16_t TITLE_HEIGHT = 25;
    static constexpr int16_t ROW_HEIGHT = 20;
    static constexpr int16_t GAUGE_X = 170;
    static constexpr int16_t GAUGE_W = 63;
    static constexpr int16_t GAUGE_H = 7;

    Texture title_;
    Texture row_bg_;
    Texture leader_icon_;
    Texture gauge_frame_;
    Texture gauge_bg_;
    Texture gauge_fill_;
    std::array<Text, 6> names_;
    std::array<Text, 6> hp_labels_;
};
}  // namespace ms
