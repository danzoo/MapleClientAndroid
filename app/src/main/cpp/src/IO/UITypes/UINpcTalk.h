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

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "../Components/Slider.h"
#include "../Graphics/Animation.h"
#include "../Graphics/Text.h"
#include "../UIElement.h"
#include "TextButton.h"

namespace ms {
class UINpcTalk : public UIElement {
public:
    enum TalkType : int8_t {
        NONE = -1,
        SEND_TEXT_ONLY,
        SEND_YESNO,
        SEND_SIMPLE = 4,
        SEND_ACCEPT_DECLINE = 12,
        // below are determined by 2 style bytes when msgtype = 0
        SEND_OK,
        SEND_NEXT,
        SEND_NEXT_PREV,
        SEND_PREV,
        SEND_GET_TEXT,
        SEND_GET_NUMBER,
        LENGTH
    };

    struct NPCTalkContent {
        struct RichPiece {
            bool icon_ = false;
            Texture texture_;
            Text text_;
            Point<int16_t> offset_;
            int16_t width_ = 0;
            int16_t height_ = 0;
            int16_t left_ = 0;
            size_t cp_start_ = 0;
            size_t cp_len_ = 0;
            size_t cp_show_after_ = 0;
        };

        struct RichRow {
            std::vector<RichPiece> pieces_;
            int16_t width_ = 0;
            int16_t height_ = 0;
        };

        // One line of what is being said, read out of the whole of it before any of it is put on the
        // screen: where it stands in the conversation's words, whether it offers an answer, and in
        // what colour.
        struct Line {
            size_t start_ = 0;
            size_t end_ = 0;
            int16_t option_ = -1;
            // The line laid out whole, once. What the reader is shown of it is a prefix of this
            // layout, so the column's breaks are the ones the finished line will have and no word
            // already on the screen moves when the next one arrives.
            Text whole_;
            bool rich_ = false;
            std::vector<RichRow> rich_rows_;
        };

        // One line as it stands on the screen - cut short at whatever the character has said of it so
        // far, but keeping the class and the colour the whole of it was read in. The words said and
        // the answers offered used to be kept in two lists drawn one after the other, and each was
        // settled again from the part said so far, so a line changed from one list to the other in
        // front of the reader and jumped from above the answers to below them.
        struct Row {
            Text text_;
            bool rich_ = false;
            std::vector<RichPiece> pieces_;
            int16_t width_ = 0;
            int16_t height_ = 0;
            int16_t option_ = -1;
            // Where it stands inside the frame, before the view is taken down the words.
            Point<int16_t> position_;
        };

        void append(const Line &line, size_t shown);

        std::vector<Row> rows_;
    };

    static constexpr Type TYPE = UIElement::Type::NPC_TALK;
    static constexpr bool FOCUSED = true;
    static constexpr bool TOGGLED = false;

    UINpcTalk();

    void draw(float inter) const override;

    void update() override;

    Cursor::State send_cursor(bool clicked, Point<int16_t> cursorpos) override;

    void send_scroll(double yoffset) override;

    bool in_drag_range(Point<int16_t> cursorpos) const override;

    void send_key(int32_t keycode, bool pressed, bool escape) override;

    UIElement::Type get_type() const override;

    void change_text(int32_t npcid,
                     int8_t msgtype,
                     uint8_t style_b0,
                     uint8_t style_b1,
                     int8_t speaker,
                     const std::string &text);

    // Receives one page of a server-driven conversation. A page that offers an automatic next is
    // collected into a pending conversation and the next page is requested at once, so the whole
    // conversation is known before the dialog is put up and its scroll bar is laid out for every
    // page from the first frame.
    static void receive_page(int32_t npcid,
                             int8_t msgtype,
                             uint8_t style_b0,
                             uint8_t style_b1,
                             int8_t speaker,
                             const std::string &text);

    // Takes the dialog down because something else has taken the screen - a shop opened, the map
    // changed - so a dialog left waiting on an answer does not stand over what replaced it.
    static void dismiss();

    // The character is done talking: the server disposed the conversation and sent the empty stat
    // update that re-enables actions. A dialog still waiting on its answer is taken down at once,
    // rather than held up until the wait runs out - that wait was a visible pause after the last OK.
    // A conversation that continues sends its next page instead, so this never reaches one.
    static void end_conversation();

protected:
    Button::State button_pressed(uint16_t buttonid) override;

private:
    static TalkType get_by_value(int8_t value, uint8_t style_b0, uint8_t style_b1);

    // Puts up the dialog for a conversation whose whole text is known, starting its typewriter.
    static void present_page(int32_t npcid,
                             int8_t msgtype,
                             uint8_t style_b0,
                             uint8_t style_b1,
                             int8_t speaker,
                             const std::string &text,
                             bool server_done);

    std::string format_text(const std::string &tx, const int32_t &npcid);

    // Reads the whole of what is being said and settles once, for each of its lines, whether it is
    // spoken or answered and in what colour it is read. Reading it off the part said so far instead is
    // what let a line change its mind in front of the reader.
    std::vector<NPCTalkContent::Line> line_plan(const std::string &text);

    std::vector<NPCTalkContent::RichRow> layout_rich_line(
        const std::string &line,
        Color::Name base_color);

    // The dialog as it stands once the reader has been shown this many bytes of the words: every line
    // begun is a line of its own, cut short where the showing stopped, in the order they are read.
    NPCTalkContent content_for(size_t shown) const;

    // Where the words are put relative to the frame, before the view is taken down them.
    Point<int16_t> scroll_shift() const;

    void reset_content_pos();

    // Whether the pointer sits on the portrait column at the left of the frame, where the window can
    // be dragged by.
    bool is_in_drag_range(Point<int16_t> cursorpos) const;

    // Puts up as much of what is being said as the reader has been shown, and lets the view ride
    // along after it.
    void reveal();

    // Moves the view down far enough that the character being said is still inside the frame.
    void follow_caret();

    // Whether there is more coming than the reader has been shown yet.
    bool typing() const;

    // The frame is this tall for every dialog, however much or little there is to read. It used to be
    // sized to the words, which once the pages run together into one conversation meant the window
    // stretched downward a line at a time while the character talked and took the buttons with it - a
    // shape changing under the reader's own eyes is not one they can read. This is the tallest the
    // frame used to be able to become, so nothing that fitted before has to be scrolled now; anything
    // taller goes to the bar.
    static constexpr int16_t DIALOG_HEIGHT_ = 248;

    // How far one row of the scroll bar carries the words, in the units the interface is laid out in.
    // The bar used to move a whole windowful at a time, because that is what a page was; read as one
    // running text, a windowful is far too big a step to be looking for a line in. One line of the
    // dialog's own lettering is what a row is worth: the words are set in A18M, whose line is the
    // height of an 18-pixel face spaced at 1.35, and every height the layout gives back is a multiple
    // of it.
    static constexpr int16_t SCROLL_ROW_ = 25;

    // The left column of the frame, holding the speaker's portrait and name bar. It stops where the
    // text column begins, so dragging never swallows a press on the answer lines.
    static constexpr int16_t PORTRAIT_WIDTH_ = 162;

    // What the character is saying, and how far the reader has been shown of it.
    //
    // This belongs to the conversation rather than to the window, because the interface's slot for the
    // dialog is replaced by each new branch of the conversation: the object drawing the second branch
    // of what a character said is not the one that drew the first. The automatic next pages are
    // gathered into one conversation before the dialog is put up, so the words and the scroll bar are
    // laid out for all of them at once.
    struct Conversation {
        void begin(int32_t npcid, std::string said);

        int32_t npcid_ = 0;
        std::string text_;

        // Every line of text_, read out of the whole of it before any of it was said: what each line is
        // and where it stands. Kept beside the words because the words are let out a piece at a time,
        // and a line has to stay the line it was known as while the character is saying it.
        std::vector<NPCTalkContent::Line> lines_;

        // Bytes of text_ the reader has been shown. It only ever stops in front of a character that
        // draws, so a mark between the words is never seen half of.
        size_t revealed_ = 0;

        // Milliseconds kept: how long the next character has been owed.
        uint16_t typed_ = 0;

        // Where the frame was placed for this conversation.
        bool anchored_ = false;
        Point<int16_t> frame_;

        // Rows the reader is looking at, and whether the view still rides after the words. Taking the
        // bar in hand is theirs until the character starts saying something new.
        int16_t scroll_ = 0;
        bool follow_ = true;
    };

    // What has been collected of a conversation whose remaining automatic pages are still being
    // requested from the server.
    struct PendingConversation {
        bool active_ = false;
        int32_t npcid_ = 0;
        std::string text_;
        int8_t msgtype_ = 0;
        uint8_t style_b0_ = 0;
        uint8_t style_b1_ = 0;
        int8_t speaker_ = 0;
    };

    enum Buttons {
        ALL_LEVEL,
        CLOSE,
        MY_LEVEL,
        NO,
        OK,
        QAFTER,
        QCNO,
        QCYES,
        QGIVEUP,
        QNO,
        QSTART,
        QYES,
        YES,
        TEXT_BUTTON
    };

    Texture top_;
    Texture fill_;
    Texture bottom_;
    Texture nametag_;
    Animation speaker_;

    // An answer has been sent and the next page has not come back yet. The dialog is kept up while the
    // answer is in flight so a conversation that continues is not blanked between the press and the
    // reply; if nothing comes the wait runs out and the dialog is taken down.
    bool answering_ = false;
    uint16_t answer_ms_ = 0;

    // The server disposed this conversation while its message was still on the screen - some
    // characters say one thing and let go in the same breath, so the empty enableActions arrives
    // before the reader presses anything. Nothing more is coming: the next press closes at once
    // rather than waiting on a reply the disposed conversation will never send.
    bool server_done_ = false;

    NPCTalkContent content_;
    Text name_;

    int16_t height_;
    int16_t unit_rows_;
    int16_t row_max_;

    bool show_slider_;
    Slider slider_;
    TalkType type_;

    bool dragged_ = false;
    Point<int16_t> cursor_offset_;

    // What is being said, kept between the packets that carry it in pieces.
    static Conversation conversation_;
    static PendingConversation pending_;

    std::function<void(bool)> onmoved_;
};
}  // namespace ms