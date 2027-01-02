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
#include "UIQuestLog.h"

#include <imgwz/wz.hpp>

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

#include "../../Character/QuestAlarm.h"
#include "../../Character/QuestMarkers.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Graphics/GraphicsGL.h"
#include "../../Util/GameInfo.h"
#include "../Components/MapleButton.h"
#include "../UIStrings.h"
#include "UIStatusMessenger.h"

namespace ms {
namespace {
constexpr int16_t ROW_HEIGHT = 22;
constexpr int16_t LIST_X = 16;
constexpr int16_t LIST_Y = 80;
constexpr int16_t ROW_MAX_WIDTH = 248;
constexpr int16_t ROW_ICON_X = LIST_X + 2;
constexpr int16_t ROW_ICON_TOP = 5;
constexpr int16_t ROW_TEXT_X = LIST_X + 22;
constexpr int16_t ROW_TEXT_WIDTH = ROW_MAX_WIDTH - 22;
constexpr int16_t DETAIL_BODY_TOP = 124;
constexpr int16_t DETAIL_BODY_BOTTOM = 364;
constexpr int16_t DETAIL_SLIDER_X = 275;
constexpr int16_t DETAIL_SLIDER_TOP = DETAIL_BODY_TOP + 5;
constexpr int16_t DETAIL_SLIDER_BOTTOM = DETAIL_BODY_BOTTOM - 10;
constexpr int16_t DETAIL_SCROLL_STEP = 16;
constexpr int16_t DETAIL_VISIBLE_STEPS = (DETAIL_SLIDER_BOTTOM
                                          - DETAIL_SLIDER_TOP)
                                         / DETAIL_SCROLL_STEP;
constexpr int16_t ITEM_ICON_X = 16;
constexpr int16_t ITEM_ICON_SIZE = 32;
constexpr int16_t ITEM_TEXT_X = 54;
constexpr int16_t ITEM_TEXT_WIDTH = 212;
constexpr int16_t DETAIL_SUMMARY_MIN_TOP = 128;
constexpr int16_t DETAIL_NPC_CENTER_X = 234;
constexpr int16_t DETAIL_NPC_BOTTOM = 114;
constexpr int16_t DETAIL_NPC_MAX_WIDTH = 92;
constexpr int16_t DETAIL_NPC_MAX_HEIGHT = 82;

std::string quest_name(int32_t qid) {
    img::node info = img::wz::quest["QuestInfo.img"][std::to_string(qid)];
    std::string name = info["name"];

    if (name.empty()) {
        name = UIStrings::Quest::ENTRY_FALLBACK_PREFIX + std::to_string(qid);
    }

    return name;
}

bool contains_ignore_case(const std::string &text, const std::string &query) {
    if (query.empty()) {
        return true;
    }

    auto lower = [](char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
    };

    std::string haystack = text;
    std::string needle = query;
    std::transform(haystack.begin(), haystack.end(), haystack.begin(), lower);
    std::transform(needle.begin(), needle.end(), needle.begin(), lower);

    return haystack.find(needle) != std::string::npos;
}

// Cut a label down to the list width one UTF-8 code point at a time, so a Chinese name never
// loses the trailing bytes of its last character.
void trim_to_width(Text &label, int16_t max_width) {
    std::string text = label.get_text();

    while (!text.empty() && label.width() > max_width) {
        size_t end = text.size() - 1;

        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
            --end;
        }

        text.erase(end);
        label.change_text(text + "..");
    }
}

Animation load_npc_stand(int32_t npcid) {
    if (npcid <= 0) {
        return Animation();
    }

    std::string strid = std::to_string(npcid);
    strid.insert(0, 7 - strid.size(), '0');
    strid.append(".img");

    img::node src = img::wz::npc[strid];

    for (int depth = 0; depth < 4 && src; depth++) {
        std::string link = src["info"]["link"];

        if (link.empty()) {
            break;
        }

        link.append(".img");
        img::node linked = img::wz::npc[link];

        if (!linked) {
            break;
        }

        src = linked;
    }

    img::node stand = src["stand"];

    if (!stand) {
        stand = src["say"];
    }

    if (!stand) {
        return Animation();
    }

    Animation anim(stand);
    anim.set_zigzag(true);
    return anim;
}

std::string trim_blank(const std::string &text) {
    size_t begin = 0;
    size_t end = text.size();

    auto blank = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n';
    };

    while (begin < end && blank(text[begin])) {
        ++begin;
    }

    while (end > begin && blank(text[end - 1])) {
        --end;
    }

    return text.substr(begin, end - begin);
}

bool all_digits(const std::string &text) {
    return !text.empty()
           && text.find_first_not_of("0123456789") == std::string::npos;
}

std::string named_quest_text(char kind, const std::string &id) {
    switch (kind) {
        case 'p': return std::string(img::wz::string["Npc.img"][id]["name"]);
        case 'o': return std::string(img::wz::string["Mob.img"][id]["name"]);
        case 'm': return NxHelper::Map::get_map_info_by_id(std::stoi(id)).name;
        case 't':
        case 'i':
        case 'v': return ItemData::get(std::stoi(id)).get_name();
        case 'q':
        case 's': return std::string(img::wz::string["Skill.img"][id]["name"]);
        case 'h': return Stage::get().get_player().get_name();
        default: return std::string();
    }
}

// Turns a QuestInfo text into the markup the text layout understands: names substituted for
// #p/#t/#m references, the running item count for #c<item>#, icons and unsupported marks dropped.
std::string format_quest_text(const std::string &raw) {
    std::string out;
    out.reserve(raw.size() + raw.size() / 2);

    for (size_t pos = 0; pos < raw.size();) {
        const char c = raw[pos];

        if (c == '\r') {
            if (pos + 1 < raw.size() && raw[pos + 1] == '\n') {
                ++pos;
            }

            out += '\n';
            ++pos;
            continue;
        }

        if (c != '#') {
            out += c;
            ++pos;
            continue;
        }

        if (pos + 1 >= raw.size()) {
            out += c;
            ++pos;
            continue;
        }

        const char kind = raw[pos + 1];

        // #c<itemid># is the character's current stack of that item, not the orange colour mark.
        if (kind == 'c') {
            const size_t end = raw.find('#', pos + 2);

            if (end != std::string::npos && end - pos <= 14) {
                const std::string id = raw.substr(pos + 2, end - pos - 2);

                if (all_digits(id)) {
                    const int32_t count = Stage::get()
                                              .get_player()
                                              .get_inventory()
                                              .get_total_item_count(std::stoi(id));
                    out += std::to_string(count);
                    pos = end + 1;
                    continue;
                }
            }
        }

        const size_t end = raw.find('#', pos + 2);

        if (end != std::string::npos && end - pos <= 24) {
            std::string payload = raw.substr(pos + 2, end - pos - 2);

            if (!payload.empty() && payload.back() == ':') {
                payload.pop_back();
            }

            const bool digits = all_digits(payload);
            const bool named = kind == 'p' || kind == 'o' || kind == 'm'
                               || kind == 't' || kind == 'i' || kind == 'v'
                               || kind == 'q' || kind == 's';

            if ((named && digits)
                || (kind == 'h' && (digits || payload.empty() || payload == " "))) {
                if (kind != 'i' && kind != 'v') {
                    out += named_quest_text(kind, digits ? payload : std::string());
                }

                pos = end + 1;
                continue;
            }

            if (kind == 'W') {
                pos = end + 1;
                continue;
            }

            if (digits && kind != 'b' && kind != 'k' && kind != 'r'
                && kind != 'g') {
                pos = end + 1;
                continue;
            }
        }

        // Marks the text layout colours itself.
        if (kind == 'b' || kind == 'k' || kind == 'r' || kind == 'g') {
            out += '#';
            out += kind;
            pos += 2;
            continue;
        }

        // Marks it does not know (bold, line, option, fallback colour) are dropped.
        if (kind == 'e' || kind == 'n' || kind == 'l' || kind == 'c') {
            pos += 2;
            continue;
        }

        if (kind == 'L') {
            const size_t tag_end = raw.find('#', pos + 2);

            if (tag_end != std::string::npos && tag_end - pos <= 6) {
                pos = tag_end + 1;
            } else {
                pos += 2;
            }
            continue;
        }

        out += c;
        ++pos;
    }

    return out;
}

std::string item_ref_name(int32_t item_id) {
    const std::string &name = ItemData::get(item_id).get_name();

    return name.empty() ? std::to_string(item_id) : name;
}

// A demand/reward summary line that stands for one item: "#i<itemid>:# ..." or "#i<itemid># ...".
bool parse_item_line(const std::string &line,
                     int32_t &item_id,
                     std::string &rest) {
    const size_t start = line.find("#i");

    if (start == std::string::npos) {
        return false;
    }

    const size_t end = line.find('#', start + 2);

    if (end == std::string::npos) {
        return false;
    }

    std::string id = line.substr(start + 2, end - start - 2);

    if (!id.empty() && id.back() == ':') {
        id.pop_back();
    }

    if (!all_digits(id)) {
        return false;
    }

    item_id = std::atoi(id.c_str());
    rest = line.substr(0, start) + line.substr(end + 1);
    return true;
}

int16_t heading_height(QuestDetailHeading heading) {
    switch (heading) {
        case QuestDetailHeading::SUMMARY: return 21;
        case QuestDetailHeading::START: return 21;
        case QuestDetailHeading::REWARD: return 18;
        case QuestDetailHeading::BASIC: return 12;
        case QuestDetailHeading::PROB: return 12;
        case QuestDetailHeading::SELECT: return 11;
        default: return 0;
    }
}
}  // namespace

UIQuestLog::UIQuestLog(const QuestLog &ql) :
    UIDragElement<PosQUEST>(),
    questlog_(ql) {
    tab_ = Buttons::TAB0;

    img::node close = img::wz::ui["Basic.img"]["BtClose3"];
    img::node quest = img::wz::ui["UIWindow2.img"]["Quest"];
    img::node list = quest["list"];
    img::node icons = quest["icon"];

    icon_available_ = Texture(icons["icon0"]);
    icon_in_progress_ = Animation(icons["icon2"]);
    icon_completable_ = Animation(icons["icon3"]);
    icon_completed_ = Texture(icons["icon4"]);

    img::node backgrnd = list["backgrnd"];
    bg_dimensions_ = Texture(backgrnd).get_dimensions();

    sprites_.emplace_back(backgrnd);
    sprites_.emplace_back(list["backgrnd2"]);

    notice_sprites_.emplace_back(list["notice0"]);
    notice_sprites_.emplace_back(list["notice1"]);
    notice_sprites_.emplace_back(list["notice2"]);

    img::node taben = list["Tab"]["enabled"];
    img::node tabdis = list["Tab"]["disabled"];

    buttons_[Buttons::TAB0] =
        std::make_unique<TwoSpriteButton>(tabdis["0"], taben["0"]);
    buttons_[Buttons::TAB1] =
        std::make_unique<TwoSpriteButton>(tabdis["1"], taben["1"]);
    buttons_[Buttons::TAB2] =
        std::make_unique<TwoSpriteButton>(tabdis["2"], taben["2"]);
    buttons_[Buttons::CLOSE] =
        std::make_unique<MapleButton>(close, Point<int16_t>(275, 6));
    buttons_[Buttons::SEARCH] = std::make_unique<MapleButton>(list["BtSearch"]);
    buttons_[Buttons::ALL_LEVEL] =
        std::make_unique<MapleButton>(list["BtAllLevel"]);
    buttons_[Buttons::MY_LOCATION] =
        std::make_unique<MapleButton>(list["BtMyLocation"]);

    img::node qinfo = quest["quest_info"];
    detail_sprites_.emplace_back(qinfo["backgrnd"]);
    detail_sprites_.emplace_back(qinfo["backgrnd2"]);
    detail_sprites_.emplace_back(qinfo["backgrnd3"]);
    head_summary_ = qinfo["summary_icon"]["summary"];
    head_start_ = qinfo["summary_icon"]["startcondition"];
    head_reward_ = qinfo["summary_icon"]["reward"];
    head_basic_ = qinfo["summary_icon"]["basic"];
    head_prob_ = qinfo["summary_icon"]["prob"];
    head_select_ = qinfo["summary_icon"]["select"];

    buttons_[Buttons::DETAIL_CLOSE] = std::make_unique<MapleButton>(
        qinfo["BtClose"],
        Point<int16_t>(bg_dimensions_.x(), 0));
    buttons_[Buttons::DETAIL_CLOSE]->set_active(false);

    constexpr int16_t TRACK_BUTTON_RIGHT_MARGIN = 10;
    Texture track_art(qinfo["BtArlim"]["normal"]["0"]);
    const int16_t track_x = static_cast<int16_t>(
        bg_dimensions_.x()
        + (DETAIL_WIDTH - TRACK_BUTTON_RIGHT_MARGIN - track_art.width())
        + track_art.get_origin().x());
    buttons_[Buttons::TRACK] = std::make_unique<MapleButton>(
        qinfo["BtArlim"],
        Point<int16_t>(track_x, 0));
    buttons_[Buttons::TRACK]->set_active(false);

    detail_title_ = Text(Text::Font::A13B,
                         Text::Alignment::LEFT,
                         Color::Name::WHITE,
                         "",
                         140,
                         true,
                         0);
    detail_desc_ = Text(Text::Font::A12M,
                        Text::Alignment::LEFT,
                        Color::Name::MINESHAFT,
                        "",
                        258,
                        true,
                        2);

    search_area_ = list["searchArea"];
    complete_count_ = list["completeCount"];
    auto search_area_dim = search_area_.get_dimensions();
    auto search_area_origin = search_area_.get_origin().abs();

    auto search_pos_adj = Point<int16_t>(29, 0);
    auto search_dim_adj = Point<int16_t>(-80, 0);

    auto search_pos = search_area_origin + search_pos_adj;
    auto search_dim = search_pos + search_area_dim + search_dim_adj;

    search_ = Textfield(Text::Font::A11M,
                        Text::Alignment::LEFT,
                        Color::Name::BOULDER,
                        Rectangle<int16_t>(search_pos, search_dim),
                        19);
    search_.set_enter_callback([this](std::string text) {
        if (text != query_) {
            query_ = std::move(text);
            rebuild();
        }
    });
    placeholder_ = Text(Text::Font::A11M,
                        Text::Alignment::LEFT,
                        Color::Name::BOULDER,
                        UIStrings::Quest::SEARCH_PLACEHOLDER);

    for (Text &label : row_labels_) {
        label = Text(Text::Font::A15M,
                     Text::Alignment::LEFT,
                     Color::Name::BLACK);
    }

    slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                     Range<int16_t>(75, 354),
                     276,
                     VISIBLE_ROWS,
                     VISIBLE_ROWS,
                     [this](bool upwards) {
                         change_offset(offset_ + (upwards ? -1 : 1));
                     });

    detail_slider_ = Slider(Slider::Type::DEFAULT_SILVER,
                            Range<int16_t>(DETAIL_SLIDER_TOP,
                                           DETAIL_SLIDER_BOTTOM),
                            DETAIL_SLIDER_X,
                            DETAIL_VISIBLE_STEPS,
                            DETAIL_VISIBLE_STEPS,
                            [this](bool upwards) {
                                change_detail_row(upwards ? -1 : 1);
                            });

    questlog_revision_ = questlog_.get_revision();
    markers_revision_ = QuestMarkers::get_revision();
    alarm_revision_ = QuestAlarm::get_revision();

    change_tab(tab_);

    dimension_ = bg_dimensions_;
    drag_area_ = Point<int16_t>(dimension_.x(), 20);
}

void UIQuestLog::draw(float alpha) const {
    UIElement::draw_sprites(alpha);

    if (tab_ == Buttons::TAB2) {
        complete_count_.draw(position_);
    } else {
        search_area_.draw(position_);
        search_.draw(position_);

        if (search_.get_state() == Textfield::State::NORMAL
            && search_.empty()) {
            placeholder_.draw(position_ + Point<int16_t>(39, 51));
        }
    }

    if (rows_.empty()) {
        Point<int16_t> notice_position = Point<int16_t>(0, 26);

        if (tab_ == Buttons::TAB0) {
            notice_sprites_[0].draw(
                position_ + notice_position + Point<int16_t>(9, 0),
                alpha);
        } else if (tab_ == Buttons::TAB1) {
            notice_sprites_[1].draw(position_ + notice_position, alpha);
        } else {
            notice_sprites_[2].draw(
                position_ + notice_position + Point<int16_t>(-10, 0),
                alpha);
        }
    } else {
        if (detail_open_) {
            for (int16_t i = 0; i < VISIBLE_ROWS; i++) {
                const size_t index = static_cast<size_t>(offset_)
                                     + static_cast<size_t>(i);

                if (index >= rows_.size()) {
                    break;
                }

                if (rows_[index].qid == selected_qid_) {
                    const Point<int16_t> row_pos =
                        position_
                        + Point<int16_t>(LIST_X, LIST_Y + i * ROW_HEIGHT);
                    GraphicsGL::get().draw_rectangle(row_pos.x() - 6,
                                                     row_pos.y() + 1,
                                                     ROW_MAX_WIDTH + 12,
                                                     ROW_HEIGHT,
                                                     0.25f,
                                                     0.60f,
                                                     0.95f,
                                                     0.20f);
                }
            }
        }

        for (int16_t i = 0; i < VISIBLE_ROWS; i++) {
            if (static_cast<size_t>(offset_) + static_cast<size_t>(i)
                >= rows_.size()) {
                break;
            }

            const Point<int16_t> icon_pos =
                position_
                + Point<int16_t>(
                    ROW_ICON_X,
                    static_cast<int16_t>(LIST_Y + i * ROW_HEIGHT
                                         + ROW_ICON_TOP));

            switch (row_icons_[i]) {
                case RowIcon::AVAILABLE:
                    icon_available_.draw(icon_pos);
                    break;
                case RowIcon::IN_PROGRESS:
                    icon_in_progress_.draw(DrawArgument(icon_pos), alpha);
                    break;
                case RowIcon::COMPLETABLE:
                    icon_completable_.draw(DrawArgument(icon_pos), alpha);
                    break;
                case RowIcon::COMPLETED:
                    icon_completed_.draw(icon_pos);
                    break;
                default: break;
            }

            row_labels_[i].draw(
                position_ + Point<int16_t>(ROW_TEXT_X, row_text_y_[i]));
        }
    }

    slider_.draw(position_);

    if (detail_open_) {
        const Point<int16_t> detail_pos =
            position_ + Point<int16_t>(bg_dimensions_.x(), 0);

        for (const Sprite &sprite : detail_sprites_) {
            sprite.draw(detail_pos, alpha);
        }

        detail_title_.draw(
            detail_pos + Point<int16_t>(32, 35),
            Range<int16_t>(detail_pos.y() + 30, detail_pos.y() + 118));

        const Point<int16_t> npc_dim = detail_npc_.get_dimensions();

        if (npc_dim.x() > 0 && npc_dim.y() > 0) {
            const float scale = std::min(
                1.0f,
                std::min(static_cast<float>(DETAIL_NPC_MAX_WIDTH)
                             / static_cast<float>(npc_dim.x()),
                         static_cast<float>(DETAIL_NPC_MAX_HEIGHT)
                             / static_cast<float>(npc_dim.y())));
            const Point<int16_t> anchor(
                static_cast<int16_t>(detail_pos.x() + DETAIL_NPC_CENTER_X),
                static_cast<int16_t>(detail_pos.y() + DETAIL_NPC_BOTTOM));
            detail_npc_.draw(
                DrawArgument(anchor, anchor, -scale, scale, 1.0f),
                alpha);
        }

        const Range<int16_t> body_clip(
            static_cast<int16_t>(detail_pos.y() + DETAIL_BODY_TOP),
            static_cast<int16_t>(detail_pos.y() + DETAIL_BODY_BOTTOM));

        if (!detail_desc_.empty()) {
            detail_desc_.draw(
                detail_pos
                    + Point<int16_t>(16,
                                     static_cast<int16_t>(DETAIL_BODY_TOP + 6
                                                          - detail_scroll_)),
                body_clip);
        }

        if (!detail_pieces_.empty()) {
            for (const DetailPiece &piece : detail_pieces_) {
                if (piece.kind == DetailPiece::Kind::HEADING) {
                    const Texture *heading = nullptr;

                    switch (piece.heading) {
                        case QuestDetailHeading::SUMMARY:
                            heading = &head_summary_;
                            break;
                        case QuestDetailHeading::START:
                            heading = &head_start_;
                            break;
                        case QuestDetailHeading::REWARD:
                            heading = &head_reward_;
                            break;
                        case QuestDetailHeading::BASIC:
                            heading = &head_basic_;
                            break;
                        case QuestDetailHeading::PROB:
                            heading = &head_prob_;
                            break;
                        case QuestDetailHeading::SELECT:
                            heading = &head_select_;
                            break;
                        default: break;
                    }

                    const int16_t heading_local_y = static_cast<int16_t>(
                        DETAIL_BODY_TOP + piece.y - detail_scroll_);

                    if (heading && heading->is_valid()
                        && heading_local_y >= DETAIL_BODY_TOP
                        && heading_local_y + heading_height(piece.heading)
                               <= DETAIL_BODY_BOTTOM) {
                        heading->draw(detail_pos
                                      + Point<int16_t>(16, heading_local_y));
                    }
                } else if (piece.kind == DetailPiece::Kind::TEXT) {
                    if (piece.text_index >= detail_texts_.size()) {
                        continue;
                    }

                    detail_texts_[piece.text_index].draw(
                        detail_pos
                            + Point<int16_t>(
                                18,
                                static_cast<int16_t>(DETAIL_BODY_TOP + piece.y
                                                     - detail_scroll_)),
                        body_clip);
                } else {
                    if (piece.text_index >= detail_texts_.size()) {
                        continue;
                    }

                    const int16_t row_local_y = static_cast<int16_t>(
                        DETAIL_BODY_TOP + piece.y - detail_scroll_);
                    const ItemData &item = ItemData::get(piece.item_id);
                    const Texture &icon = item.get_icon(false);

                    if (icon.is_valid() && row_local_y >= DETAIL_BODY_TOP
                        && row_local_y + piece.height <= DETAIL_BODY_BOTTOM) {
                        const Point<int16_t> origin = icon.get_origin();
                        const int16_t icon_x = static_cast<int16_t>(
                            ITEM_ICON_X + (ITEM_ICON_SIZE - icon.width()) / 2);
                        const int16_t icon_y = static_cast<int16_t>(
                            row_local_y
                            + (piece.height - icon.height()) / 2);
                        icon.draw(detail_pos
                                  + Point<int16_t>(
                                      static_cast<int16_t>(icon_x + origin.x()),
                                      static_cast<int16_t>(icon_y
                                                           + origin.y())));
                    }

                    const Text &label = detail_texts_[piece.text_index];
                    const Text::VerticalInk ink = label.ink_vertical();
                    const int16_t text_y = static_cast<int16_t>(
                        row_local_y
                        + (piece.height - (ink.bottom - ink.top)) / 2
                        - ink.top + 2);
                    label.draw(detail_pos + Point<int16_t>(ITEM_TEXT_X, text_y),
                               body_clip);
                }
            }
        }

        detail_slider_.draw(detail_pos);
    }

    UIElement::draw_buttons(alpha);
}

void UIQuestLog::update() {
    UIElement::update();

    detail_npc_.update();
    icon_in_progress_.update();
    icon_completable_.update();

    search_.update(position_);

    if (tab_ != Buttons::TAB2) {
        const std::string &text = search_.get_text();

        if (text != query_) {
            query_ = text;
            rebuild();
        }
    }

    const uint32_t questlog_revision = questlog_.get_revision();
    const uint32_t markers_revision = QuestMarkers::get_revision();
    const uint32_t alarm_revision = QuestAlarm::get_revision();

    if (questlog_revision != questlog_revision_
        || markers_revision != markers_revision_) {
        questlog_revision_ = questlog_revision;
        markers_revision_ = markers_revision;
        alarm_revision_ = alarm_revision;
        rebuild();
    } else if (alarm_revision != alarm_revision_) {
        alarm_revision_ = alarm_revision;

        if (selected_qid_ >= 0) {
            refresh_track_button(
                questlog_.get_status(static_cast<int16_t>(selected_qid_)));
        }
    }
}

void UIQuestLog::toggle_active() {
    UIElement::toggle_active();

    if (active_) {
        change_tab(tab_);
    } else {
        search_.set_state(Textfield::State::DISABLED);
    }
}

void UIQuestLog::send_key(int32_t keycode, bool pressed, bool escape) {
    if (pressed) {
        if (escape) {
            if (detail_open_) {
                close_detail();
            } else {
                close();
            }
        } else if (keycode == KeyAction::Id::TAB) {
            uint16_t new_tab = tab_;

            if (new_tab < Buttons::TAB2) {
                new_tab++;
            } else {
                new_tab = Buttons::TAB0;
            }

            change_tab(new_tab);
        }
    }
}

void UIQuestLog::send_scroll(double yoffset) {
    if (detail_open_) {
        const Point<int16_t> cursor = UI::get().get_cursor_position();
        const Point<int16_t> detail_pos =
            position_ + Point<int16_t>(bg_dimensions_.x(), 0);
        const Rectangle<int16_t> detail_area(
            detail_pos,
            detail_pos + Point<int16_t>(DETAIL_WIDTH, bg_dimensions_.y()));

        if (detail_area.contains(cursor)) {
            if (detail_slider_.isenabled()) {
                detail_slider_.send_scroll(yoffset);
            }

            return;
        }
    }

    if (slider_.isenabled()) {
        slider_.send_scroll(yoffset);
    }
}

Cursor::State UIQuestLog::send_cursor(bool clicking, Point<int16_t> cursorpos) {
    if (Cursor::State new_state = search_.send_cursor(cursorpos, clicking)) {
        return new_state;
    }

    search_.update(position_);

    Point<int16_t> relative = cursorpos - position_;

    if (slider_.isenabled()) {
        if (Cursor::State new_state = slider_.send_cursor(relative, clicking)) {
            return new_state;
        }
    }

    if (detail_open_ && detail_slider_.isenabled()) {
        const Point<int16_t> detail_relative =
            cursorpos - (position_ + Point<int16_t>(bg_dimensions_.x(), 0));

        if (Cursor::State new_state =
                detail_slider_.send_cursor(detail_relative, clicking)) {
            return new_state;
        }
    }

    if (clicking) {
        if (const int32_t qid = row_at(cursorpos); qid >= 0) {
            select_quest(qid);

            return Cursor::State::IDLE;
        }
    }

    return UIDragElement::send_cursor(clicking, cursorpos);
}

UIElement::Type UIQuestLog::get_type() const {
    return TYPE;
}

Button::State UIQuestLog::button_pressed(uint16_t buttonid) {
    switch (buttonid) {
        case Buttons::TAB0:
        case Buttons::TAB1:
        case Buttons::TAB2:
            change_tab(buttonid);

            return Button::State::IDENTITY;
        case Buttons::CLOSE: close(); break;
        case Buttons::SEARCH: rebuild(); break;
        case Buttons::DETAIL_CLOSE: close_detail(); break;
        case Buttons::TRACK: {
            if (selected_qid_ < 0) {
                break;
            }

            const int16_t qid = static_cast<int16_t>(selected_qid_);

            if (QuestAlarm::is_tracked(qid)) {
                QuestAlarm::untrack(qid);

                return Button::State::NORMAL;
            }

            if (!QuestAlarm::track(qid)) {
                if (auto messenger =
                        UI::get().get_element<UIStatusMessenger>()) {
                    messenger->get().show_status(
                        Color::Name::WHITE,
                        UIStrings::Quest::HELPER_FULL);
                }

                return Button::State::NORMAL;
            }

            return Button::State::SELECTED;
        }
        default: break;
    }

    return Button::State::NORMAL;
}

void UIQuestLog::change_tab(uint16_t tabid) {
    uint16_t oldtab = tab_;
    tab_ = tabid;

    if (oldtab != tab_) {
        buttons_[Buttons::TAB0 + oldtab]->set_state(Button::State::NORMAL);
    }

    buttons_[Buttons::TAB0 + tab_]->set_state(Button::State::PRESSED);
    buttons_[Buttons::ALL_LEVEL]->set_active(tab_ == Buttons::TAB0);
    buttons_[Buttons::MY_LOCATION]->set_active(tab_ == Buttons::TAB0);
    buttons_[Buttons::SEARCH]->set_active(tab_ != Buttons::TAB2);

    if (tab_ == Buttons::TAB2) {
        search_.set_state(Textfield::State::DISABLED);
    } else {
        search_.set_state(Textfield::State::NORMAL);
    }

    rebuild();
}

void UIQuestLog::rebuild() {
    rows_.clear();

    auto add_row = [this](int32_t qid, RowIcon icon) {
        std::string name = quest_name(qid);

        if (tab_ != Buttons::TAB2 && !contains_ignore_case(name, query_)) {
            return;
        }

        rows_.push_back({ qid, std::move(name), icon });
    };

    if (tab_ == Buttons::TAB0) {
        for (int32_t qid : QuestMarkers::available_quests()) {
            add_row(qid, RowIcon::AVAILABLE);
        }
    } else if (tab_ == Buttons::TAB1) {
        std::set<int16_t> ids;

        for (const auto &entry : questlog_.get_started()) {
            ids.insert(entry.first);
        }

        for (const auto &entry : questlog_.get_in_progress()) {
            ids.insert(entry.first);
        }

        for (int16_t qid : ids) {
            add_row(qid,
                    QuestMarkers::is_completable(qid)
                        ? RowIcon::COMPLETABLE
                        : RowIcon::IN_PROGRESS);
        }
    } else {
        for (const auto &entry : questlog_.get_completed()) {
            add_row(entry.first, RowIcon::COMPLETED);
        }
    }

    const int16_t total = static_cast<int16_t>(rows_.size());
    slider_.setrows(VISIBLE_ROWS, total);
    slider_.setenabled(total > VISIBLE_ROWS);
    change_offset(0);

    if (selected_qid_ >= 0) {
        refresh_detail();
    }
}

void UIQuestLog::change_offset(int16_t new_offset) {
    const int16_t max_offset = std::max<int16_t>(
        0,
        static_cast<int16_t>(rows_.size()) - VISIBLE_ROWS);
    offset_ = std::clamp<int16_t>(new_offset, 0, max_offset);
    refresh_labels();
}

void UIQuestLog::refresh_labels() {
    for (int16_t i = 0; i < VISIBLE_ROWS; i++) {
        const size_t index = static_cast<size_t>(offset_)
                             + static_cast<size_t>(i);
        const int16_t row_top = static_cast<int16_t>(LIST_Y + i * ROW_HEIGHT);

        if (index < rows_.size()) {
            row_icons_[i] = rows_[index].icon;
            row_labels_[i].change_color(Color::Name::BLACK);
            row_labels_[i].change_text(rows_[index].name);
            trim_to_width(row_labels_[i], ROW_TEXT_WIDTH);

            // Text lays its first baseline at the font linespace below the draw point; centre the
            // real glyph ink inside the row so the selection bar wraps the words evenly. The
            // measured ink box sits a few pixels above the painted glyphs, so nudge it down.
            const Text::VerticalInk ink = row_labels_[i].ink_vertical();
            const int16_t ink_height = ink.bottom - ink.top;
            row_text_y_[i] = static_cast<int16_t>(
                row_top + (ROW_HEIGHT - ink_height) / 2 - ink.top + 2);
        } else {
            row_icons_[i] = RowIcon::NONE;
            row_labels_[i].change_text("");
            row_text_y_[i] = row_top;
        }
    }
}

void UIQuestLog::refresh_detail() {
    if (selected_qid_ < 0) {
        return;
    }

    const int32_t qid = selected_qid_;
    const std::string key = std::to_string(qid);
    img::node info = img::wz::quest["QuestInfo.img"][key];
    const int8_t status = questlog_.get_status(static_cast<int16_t>(qid));

    refresh_track_button(status);

    detail_title_.change_text(quest_name(qid));

    img::node check = img::wz::quest["Check.img"][key];
    int32_t start_npc = -1;
    int32_t end_npc = -1;

    if (check) {
        start_npc = static_cast<int32_t>(
            check["0"]["npc"].get_integer(-1));
        end_npc = static_cast<int32_t>(
            check["1"]["npc"].get_integer(start_npc));
    }

    const int32_t npc_id = start_npc > 0 ? start_npc : end_npc;

    if (npc_id != detail_npc_id_) {
        detail_npc_id_ = npc_id;
        detail_npc_ = load_npc_stand(npc_id);
    }

    std::string desc;

    if (status == 0) {
        desc = std::string(info["0"]);

        if (desc.empty()) {
            desc = std::string(info["1"]);
        }
    } else if (status == 1) {
        desc = std::string(info["1"]);

        if (desc.empty()) {
            desc = std::string(info["0"]);
        }
    } else {
        desc = std::string(info["2"]);

        if (desc.empty()) {
            desc = std::string(info["1"]);
        }
    }

    detail_desc_.change_text(trim_blank(format_quest_text(desc)));

    const int16_t desc_height =
        detail_desc_.empty() ? 0 : detail_desc_.height();
    const int16_t flow_top =
        desc_height > 0 ? static_cast<int16_t>(6 + desc_height + 8) : 6;
    const int16_t summary_top =
        std::max<int16_t>(flow_top, DETAIL_SUMMARY_MIN_TOP);

    detail_texts_.clear();
    detail_pieces_.clear();
    detail_texts_.reserve(16);

    int16_t y = static_cast<int16_t>(summary_top + 2);

    auto add_heading = [&](QuestDetailHeading heading) {
        const int16_t h = heading_height(heading);
        detail_pieces_.push_back({ DetailPiece::Kind::HEADING,
                                   heading,
                                   y,
                                   h,
                                   0,
                                   0 });
        y = static_cast<int16_t>(y + h);
    };

    auto add_text = [&](const std::string &raw) {
        std::string text = trim_blank(format_quest_text(raw));

        if (text.empty()) {
            return;
        }

        Text label(Text::Font::A11M,
                   Text::Alignment::LEFT,
                   Color::Name::MINESHAFT,
                   text,
                   246,
                   true,
                   1);
        const int16_t h = label.height();
        const size_t index = detail_texts_.size();
        detail_texts_.push_back(std::move(label));
        detail_pieces_.push_back({ DetailPiece::Kind::TEXT,
                                   QuestDetailHeading::NONE,
                                   y,
                                   h,
                                   0,
                                   index });
        y = static_cast<int16_t>(y + h + 2);
    };

    auto add_item = [&](int32_t item_id, const std::string &raw) {
        std::string text = trim_blank(format_quest_text(raw));
        const ItemData &item = ItemData::get(item_id);
        const Texture &icon = item.get_icon(false);

        if (text.empty()) {
            text = item.get_name();
        }

        if (text.empty() && !icon.is_valid()) {
            return;
        }

        Text label(Text::Font::A11M,
                   Text::Alignment::LEFT,
                   Color::Name::MINESHAFT,
                   text,
                   ITEM_TEXT_WIDTH,
                   true,
                   1);
        int16_t row_h = ITEM_ICON_SIZE;

        if (icon.is_valid() && icon.height() > row_h) {
            row_h = icon.height();
        }

        if (label.height() > row_h) {
            row_h = label.height();
        }

        const size_t index = detail_texts_.size();
        detail_texts_.push_back(std::move(label));
        detail_pieces_.push_back({ DetailPiece::Kind::ITEM,
                                   QuestDetailHeading::NONE,
                                   y,
                                   row_h,
                                   item_id,
                                   index });
        y = static_cast<int16_t>(y + row_h + 2);
    };

    auto add_summary_lines = [&](const std::string &raw) {
        size_t pos = 0;

        while (pos <= raw.size()) {
            const size_t end = raw.find('\n', pos);
            std::string line = raw.substr(
                pos,
                end == std::string::npos ? std::string::npos : end - pos);

            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            int32_t item_id = 0;
            std::string rest;

            if (parse_item_line(line, item_id, rest)) {
                add_item(item_id, rest);
            } else {
                add_text(line);
            }

            if (end == std::string::npos) {
                break;
            }

            pos = end + 1;
        }
    };

    auto add_reward_summary = [&](const std::string &raw) {
        QuestDetailHeading heading = QuestDetailHeading::BASIC;
        std::string segment;

        auto flush = [&]() {
            if (!trim_blank(segment).empty()) {
                add_heading(heading);
                add_summary_lines(segment);
            }

            segment.clear();
        };

        for (size_t pos = 0; pos < raw.size();) {
            if (raw[pos] == '#' && pos + 1 < raw.size()
                && raw[pos + 1] == 'W') {
                const size_t end = raw.find('#', pos + 2);

                if (end != std::string::npos && end - pos <= 16) {
                    const std::string tag =
                        raw.substr(pos + 2, end - pos - 2);
                    flush();

                    if (tag == "prob") {
                        heading = QuestDetailHeading::PROB;
                    } else if (tag == "select") {
                        heading = QuestDetailHeading::SELECT;
                    } else {
                        heading = QuestDetailHeading::BASIC;
                    }

                    pos = end + 1;
                    continue;
                }
            }

            segment += raw[pos++];
        }

        flush();
    };

    const std::string summary = info["summary"];
    const std::string demand = info["demandSummary"];
    const std::string reward = info["rewardSummary"];
    const bool show_details = status != 0;

    if (!summary.empty()) {
        add_heading(QuestDetailHeading::SUMMARY);
        add_summary_lines(summary);
    }

    if (show_details && !demand.empty()) {
        add_heading(QuestDetailHeading::START);
        add_summary_lines(demand);
    } else {
        img::node check = img::wz::quest["Check.img"][key];

        if (check) {
            img::node start = check["0"];
            const int32_t lvmin =
                static_cast<int32_t>(start["lvmin"].get_integer(0));
            const int32_t lvmax =
                static_cast<int32_t>(start["lvmax"].get_integer(0));
            bool heading_added = false;

            auto ensure_heading = [&]() {
                if (!heading_added) {
                    add_heading(QuestDetailHeading::START);
                    heading_added = true;
                }
            };

            if (lvmin > 1 || lvmax > 0) {
                ensure_heading();
                std::string line =
                    UIStrings::Quest::LEVEL_PREFIX
                    + std::to_string(std::max<int32_t>(lvmin, 1));

                if (lvmax > 0) {
                    line += " ~ " + std::to_string(lvmax);
                }

                add_text(line);
            }

            Player &player = Stage::get().get_player();

            auto add_required_items = [&](img::node items) {
                for (auto entry : items) {
                    const int32_t item_id =
                        static_cast<int32_t>(entry["id"].get_integer(-1));
                    const int32_t count =
                        static_cast<int32_t>(entry["count"].get_integer(0));

                    if (item_id <= 0 || count <= 0) {
                        continue;
                    }

                    ensure_heading();
                    const int32_t have =
                        player.get_inventory().get_total_item_count(item_id);
                    add_item(item_id,
                             item_ref_name(item_id) + " "
                                 + std::to_string(have) + " / "
                                 + std::to_string(count));
                }
            };

            if (show_details) {
                add_required_items(start["item"]);
                add_required_items(check["1"]["item"]);
            }
        }
    }

    if (show_details && !reward.empty()) {
        add_reward_summary(reward);
    } else if (show_details) {
        img::node act = img::wz::quest["Act.img"][key]["1"];

        if (act) {
            bool heading_added = false;

            auto ensure_heading = [&]() {
                if (!heading_added) {
                    add_heading(QuestDetailHeading::REWARD);
                    heading_added = true;
                }
            };

            const int32_t exp =
                static_cast<int32_t>(act["exp"].get_integer(0));
            const int32_t money =
                static_cast<int32_t>(act["money"].get_integer(0));

            if (exp > 0) {
                ensure_heading();
                add_text(UIStrings::Quest::EXP_REWARD_PREFIX + std::to_string(exp));
            }

            if (money > 0) {
                ensure_heading();
                add_text(UIStrings::Quest::MESO_REWARD_PREFIX + std::to_string(money));
            }

            for (auto entry : act["item"]) {
                const int32_t item_id =
                    static_cast<int32_t>(entry["id"].get_integer(-1));
                const int32_t count =
                    static_cast<int32_t>(entry["count"].get_integer(0));

                if (item_id <= 0 || count <= 0) {
                    continue;
                }

                ensure_heading();
                add_item(item_id,
                         item_ref_name(item_id) + " ×" + std::to_string(count));
            }
        }
    }

    int16_t content_height = 0;

    if (detail_pieces_.empty()) {
        detail_summary_top_ = 0;
        detail_summary_height_ = 0;
        content_height =
            desc_height > 0 ? static_cast<int16_t>(6 + desc_height + 4) : 0;
    } else {
        detail_summary_top_ = summary_top;
        detail_summary_height_ = std::max<int16_t>(
            112,
            static_cast<int16_t>(y - summary_top + 2));
        content_height = static_cast<int16_t>(detail_summary_top_
                                              + detail_summary_height_);
    }

    detail_max_scroll_ = std::max<int16_t>(
        0,
        static_cast<int16_t>(content_height
                             - (DETAIL_BODY_BOTTOM - DETAIL_BODY_TOP)));
    detail_max_row_ = static_cast<int16_t>(
        (detail_max_scroll_ + DETAIL_SCROLL_STEP - 1) / DETAIL_SCROLL_STEP);
    detail_row_ = std::clamp<int16_t>(detail_row_, 0, detail_max_row_);
    detail_scroll_ = std::min<int16_t>(
        static_cast<int16_t>(detail_row_ * DETAIL_SCROLL_STEP),
        detail_max_scroll_);
    detail_slider_.setrows(
        detail_row_,
        DETAIL_VISIBLE_STEPS,
        static_cast<int16_t>(DETAIL_VISIBLE_STEPS + detail_max_row_));
    detail_slider_.setenabled(detail_max_row_ > 0);
}

void UIQuestLog::change_detail_row(int16_t delta) {
    const int16_t next = static_cast<int16_t>(detail_row_ + delta);

    if (next < 0 || next > detail_max_row_) {
        return;
    }

    detail_row_ = next;
    detail_scroll_ = std::min<int16_t>(
        static_cast<int16_t>(detail_row_ * DETAIL_SCROLL_STEP),
        detail_max_scroll_);
}

void UIQuestLog::refresh_track_button(int8_t status) {
    Button *button = buttons_.at(Buttons::TRACK).get();

    if (!button) {
        return;
    }

    const bool can_track =
        detail_open_ && selected_qid_ >= 0 && status == 1;
    button->set_active(can_track);

    if (can_track) {
        button->set_state(
            QuestAlarm::is_tracked(static_cast<int16_t>(selected_qid_))
                ? Button::State::SELECTED
                : Button::State::NORMAL);
    }
}

void UIQuestLog::open_quest(int32_t qid) {
    query_.clear();
    search_.change_text("");

    if (tab_ != Buttons::TAB1) {
        change_tab(Buttons::TAB1);
    } else {
        search_.set_state(Textfield::State::NORMAL);
        rebuild();
    }

    select_quest(qid);
}

void UIQuestLog::select_quest(int32_t qid) {
    selected_qid_ = qid;
    detail_row_ = 0;
    detail_scroll_ = 0;
    set_detail_open(true);
    refresh_labels();
    refresh_detail();
}

void UIQuestLog::close_detail() {
    selected_qid_ = -1;
    detail_npc_id_ = -1;
    detail_npc_ = Animation();
    set_detail_open(false);
    refresh_labels();
}

void UIQuestLog::set_detail_open(bool open) {
    detail_open_ = open;

    if (auto *button = buttons_.at(Buttons::DETAIL_CLOSE).get(); button) {
        button->set_active(open);
    }

    if (!open) {
        if (auto *button = buttons_.at(Buttons::TRACK).get(); button) {
            button->set_active(false);
        }
    }

    dimension_ = open ? bg_dimensions_ + Point<int16_t>(DETAIL_WIDTH, 0)
                      : bg_dimensions_;
    drag_area_ = Point<int16_t>(dimension_.x(), 20);
}

int32_t UIQuestLog::row_at(Point<int16_t> cursorpos) const {
    const Point<int16_t> relative = cursorpos - position_;

    if (relative.x() < LIST_X || relative.x() >= LIST_X + ROW_MAX_WIDTH
        || relative.y() < LIST_Y
        || relative.y() >= LIST_Y + VISIBLE_ROWS * ROW_HEIGHT) {
        return -1;
    }

    const int16_t row = static_cast<int16_t>((relative.y() - LIST_Y)
                                             / ROW_HEIGHT);
    const size_t index = static_cast<size_t>(offset_)
                         + static_cast<size_t>(row);

    if (index >= rows_.size()) {
        return -1;
    }

    return rows_[index].qid;
}

bool UIQuestLog::is_in_drag_range(Point<int16_t> cursorpos) const {
    if (!is_in_range(cursorpos)) {
        return false;
    }

    uint16_t buttonid;

    if (button_at(cursorpos, buttonid)) {
        return false;
    }

    if (Rectangle<int16_t>(position_, position_ + drag_area_)
            .contains(cursorpos)) {
        return true;
    }

    if (detail_open_) {
        const Point<int16_t> detail_pos =
            position_ + Point<int16_t>(bg_dimensions_.x(), 0);
        const Point<int16_t> detail_relative = cursorpos - detail_pos;
        const Rectangle<int16_t> detail_area(
            detail_pos,
            detail_pos + Point<int16_t>(DETAIL_WIDTH, bg_dimensions_.y()));

        if (detail_area.contains(cursorpos)) {
            // The blue header band above the body carries the window, like the title strip.
            if (detail_relative.y() < DETAIL_BODY_TOP) {
                return true;
            }

            // A swipe over a scrollable detail page belongs to that scroll, not to the window;
            // with nothing to scroll the page is blank art and carries the window like the rest.
            return !detail_slider_.isenabled();
        }
    }

    return false;
}

void UIQuestLog::close() {
    search_.set_state(Textfield::State::DISABLED);
    deactivate();
}
}  // namespace ms
