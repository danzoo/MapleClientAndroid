#pragma once

#include <array>
#include <cstdint>

#include "../Components/MapleFrame.h"
#include "../Graphics/SpecialText.h"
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

    static constexpr int16_t MIN_WIDTH = 160;
    static constexpr int16_t ROW_HEIGHT = 20;
    static constexpr int16_t LEADER_X = 6;
    static constexpr int16_t STAR_GAP = 3;
    static constexpr int16_t HP_ANIM_FRAMES = 24;
    // A11M sits two pixels higher than A12M at the same draw y; this lines the digit
    // baselines up with the names drawn at -3.
    static constexpr int16_t HP_LABEL_Y = -1;
    static constexpr int16_t GAUGE_W = 63;
    static constexpr int16_t GAUGE_H = 7;
    static constexpr int16_t GAUGE_FRAME_W = 69;
    static constexpr int16_t GAUGE_RIGHT_MARGIN = 4;
    static constexpr int16_t LABEL_GAP = 4;
    static constexpr int16_t NAME_GAP = 6;
    static constexpr int16_t FRAME_LEFT = 5;
    static constexpr int16_t FRAME_RIGHT = 144;
    static constexpr int16_t FRAME_TOP = 7;
    static constexpr int16_t FRAME_BOTTOM = 7;

    MapleFrame frame_;
    Texture gauge_frame_;
    Texture gauge_bg_;
    Texture gauge_fill_;
    std::array<StrokeOutlinedText, 6> leader_stars_;
    std::array<Text, 6> names_;
    std::array<Text, 6> hp_labels_;
    std::array<Text, 6> hp_reserves_;
    std::array<int32_t, 6> row_ids_;
    std::array<float, 6> hp_ratios_;
    std::array<float, 6> hp_targets_;
    std::array<float, 6> hp_steps_;
    int16_t name_x_ = 0;
    int16_t width_ = MIN_WIDTH;
    int16_t gauge_x_ = 0;
};
}  // namespace ms
