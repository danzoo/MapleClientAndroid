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
#include "CharLook.h"

#include <algorithm>

#include "../../Constants.h"
#include "../../Data/WeaponData.h"
#include "Afterimage.h"

namespace ms {
    CharLook::CharLook(const LookEntry &entry) {
        reset();

        ear_ = entry.ear < 4 ? entry.ear : 0;
        set_body(entry.skin);
        set_hair(entry.hairid);
        set_face(entry.faceid);
        if (entry.female) {
            add_default_equip(Clothing::FEMALE_TOP_DEFAULT_ID);
            add_default_equip(Clothing::FEMALE_BOTTOM_DEFAULT_ID);
        } else {
            add_default_equip(Clothing::BOTTOM_DEFAULT_ID);
        }

        for (const auto &equip: entry.equips) {
            add_equip(equip.second);
        }
    }

    CharLook::CharLook() {
        reset();

        body_ = nullptr;
        hair_ = nullptr;
        face_ = nullptr;
    }

    void CharLook::reset() {
        flip_ = true;

        action_ = nullptr;
        actionstr_ = "";
        actframe_ = 0;
        loop_action_ = false;
        action_move_.set(Point<int16_t>());
        action_rotate_.set(0);
        action_flip_.set(false);

        attack_sound_ = Sound();
        attack_sound_frame_ = 0;
        attack_sound_pending_ = false;
        attack_sound_volume_ = 1.0f;

        set_stance(Stance::Id::STAND1);
        st_frame_.set(0);
        st_elapsed_ = 0;
        stand_step_ = 1;
        weapon_hidden_ = false;

        set_expression(Expression::Id::DEFAULT);
        exp_frame_.set(0);
        exp_elapsed_ = 0;
        exp_hold_ = 0;
        blink_repeats_ = 0;
    }

    void CharLook::draw(const DrawArgument &args,
                        Stance::Id interstance,
                        Expression::Id interexpression,
                        uint8_t interframe,
                        uint8_t interexpframe) const {
        Point<int16_t> faceshift = draw_info_.get_face_pos(interstance, interframe);
        DrawArgument faceargs =
                args + DrawArgument{faceshift, false, Point<int16_t>{}};

        if (Stance::Id::DEAD == interstance) {
            // 死态：幽灵身体 + 角色自己的完整头部（头发、帽子、脸都在）。本地玩家的墓碑与
            // 绕墓碑飘动由 Player 的死亡表现逐帧调用 draw_ghost，这里给其他角色画静止一帧。
            if (body_) {
                const auto &frames =
                    body_->ghost_frames(Body::GhostStance::STAND);

                if (!frames.empty()) {
                    draw_ghost(args.get_pos(),
                               args.get_xscale() < 0.0f,
                               frames[0],
                               interexpression,
                               interexpframe,
                               args.get_color().a());
                }
            }
            return;
        }

        if (Stance::is_climbing(interstance)) {
            body_->draw(interstance, Body::Layer::BACK_BODY, interframe, args);
            body_->draw(interstance, Body::Layer::BODY, interframe, args);
            equips_.draw(EquipSlot::Id::GLOVES,
                         interstance,
                         Clothing::Layer::BACK_GLOVE,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::GLOVES,
                         interstance,
                         Clothing::Layer::GLOVE,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::SHOES,
                         interstance,
                         Clothing::Layer::BACK_SHOES,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::SHOES,
                         interstance,
                         Clothing::Layer::SHOES,
                         interframe,
                         args);
            if (equips_.get_equip(EquipSlot::Id::BOTTOM) == 0) {
                equips_.draw(EquipSlot::Id::BOTTOM_DEFAULT, interstance, Clothing::Layer::PANTS_DEFAULT,
                             interframe, args);
            }
            equips_.draw(EquipSlot::Id::BOTTOM,
                         interstance,
                         Clothing::Layer::BACK_PANTS,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::BOTTOM,
                         interstance,
                         Clothing::Layer::PANTS,
                         interframe,
                         args);
            if (equips_.get_equip(EquipSlot::Id::TOP) == 0) {
                equips_.draw(EquipSlot::Id::TOP_DEFAULT, interstance, Clothing::Layer::TOP_DEFAULT, interframe, args);
            }
            equips_.draw(EquipSlot::Id::TOP,
                         interstance,
                         Clothing::Layer::BACK_MAIL,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::TOP,
                         interstance,
                         Clothing::Layer::TOP,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::TOP,
                         interstance,
                         Clothing::Layer::MAIL,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::CAPE,
                         interstance,
                         Clothing::Layer::CAPE,
                         interframe,
                         args);
            body_->draw(interstance, Body::Layer::BACK_HEAD, interframe, args);
            body_->draw(interstance, Body::Layer::HEAD, interframe, args);
            equips_.draw(EquipSlot::Id::EARACC,
                         interstance,
                         Clothing::Layer::EARRINGS,
                         interframe,
                         args);
            const CharEquips::CapType captype = equips_.getcaptype();
            switch (captype) {
                case CharEquips::CapType::NONE:
                case CharEquips::CapType::HEADBAND:
                    hair_->draw(interstance, Hair::Layer::BACK, interframe, args);
                    break;
                case CharEquips::CapType::HALF_COVER:
                    hair_->draw(interstance,
                                Hair::Layer::BELOW_CAP,
                                interframe,
                                args);
                    break;
                case CharEquips::CapType::FULL_COVER:
                    break;
            }
            equips_.draw(EquipSlot::Id::HAT,
                         interstance,
                         Clothing::Layer::CAP_BACK_HAIR,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::HAT,
                         interstance,
                         Clothing::Layer::BACK_CAP,
                         interframe,
                         args);
            if (captype != CharEquips::CapType::NONE) {
                equips_.draw(EquipSlot::Id::HAT,
                             interstance,
                             Clothing::Layer::CAP,
                             interframe,
                             args);
            }

            equips_.draw(EquipSlot::Id::SHIELD,
                         interstance,
                         Clothing::Layer::BACK_SHIELD,
                         interframe,
                         args);
            equips_.draw(EquipSlot::Id::SHIELD,
                         interstance,
                         Clothing::Layer::SHIELD_OVER_HAIR,
                         interframe,
                         args);
            if (!weapon_hidden_) {
                equips_.draw(EquipSlot::Id::WEAPON,
                             interstance,
                             Clothing::Layer::BACK_WEAPON,
                             interframe,
                             args);
            }
        } else {
            const bool alert_shield =
                interstance == Stance::Id::ALERT
                && equips_.get_equip(EquipSlot::Id::SHIELD) != 0;
            const int32_t weapon_id = equips_.get_weapon();
            // 飞叶镖 (1332025) tags its held art weaponOverGlove but is meant to sit
            // under the hand; other weaponOverGlove weapons (e.g. 1332014) stay above it.
            // Its prone art leaves the hand for the navel, where drawing it below the hand
            // lands under the head/arm; keep the normal front layer while lying down.
            const bool weapon_over_glove_below_hand = weapon_id == 1332025
                && interstance != Stance::Id::PRONE
                && interstance != Stance::Id::PRONESTAB;
            auto draw_weapon = [&](Clothing::Layer layer) {
                if (!alert_shield && !weapon_hidden_
                    && !(weapon_over_glove_below_hand
                         && layer == Clothing::Layer::WEAPON_OVER_GLOVE)) {
                    equips_.draw(EquipSlot::Id::WEAPON,
                                 interstance,
                                 layer,
                                 interframe,
                                 args);
                }
            };
            // Each layer draws every slot (the hat included) so the part's own z tag,
            // mapped to the canonical Misc.wz/zmap.img order below, decides where it lands.
            auto draw_equips = [&](Clothing::Layer layer) {
                equips_.draw(EquipSlot::Id::TOP,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::TOP_DEFAULT,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::BOTTOM,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::BOTTOM_DEFAULT,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::SHOES,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::GLOVES,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::CAPE,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::SHIELD,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::EARACC,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::EYE_ACC,
                             interstance,
                             layer,
                             interframe,
                             args);
                equips_.draw(EquipSlot::Id::FACE,
                             interstance,
                             layer,
                             0,
                             faceargs);
                equips_.draw(EquipSlot::Id::HAT,
                             interstance,
                             layer,
                             interframe,
                             args);
                draw_weapon(layer);
            };

            // Drawn from back to front, following Misc.wz/zmap.img.
            draw_equips(Clothing::Layer::BACK_WEAPON);
            hair_->draw(interstance,
                        Hair::Layer::BACK_BELOW_HEAD,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::BACK_SHIELD_BELOW_BODY);
            draw_equips(Clothing::Layer::BACK_MAIL);
            draw_equips(Clothing::Layer::BACK_CAP_ACCESSORY);
            draw_equips(Clothing::Layer::BACK_EARRINGS);
            body_->draw(interstance, Body::Layer::BACK_BODY, interframe, args);
            draw_equips(Clothing::Layer::BACK_GLOVE);
            draw_equips(Clothing::Layer::BACK_WEAPON_OVER_GLOVE);
            draw_equips(Clothing::Layer::BACK_PANTS);
            draw_equips(Clothing::Layer::BACK_SHOES);
            draw_equips(Clothing::Layer::BACK_PANTS_OVER_MAIL);
            // backHead sits just behind backCape/backHair/backCap so the back of the head
            // is covered by the hat and hair on turnaround frames instead of drawing over them.
            body_->draw(interstance, Body::Layer::BACK_HEAD, interframe, args);
            draw_equips(Clothing::Layer::BACK_CAPE);
            hair_->draw(interstance, Hair::Layer::BELOW_CAP, interframe, args);
            draw_equips(Clothing::Layer::CAP_BACK_HAIR_BELOW_CAP);
            draw_equips(Clothing::Layer::BACK_WEAPON_OVER_HEAD);
            hair_->draw(interstance, Hair::Layer::BACK, interframe, args);
            draw_equips(Clothing::Layer::CAP_BACK_HAIR);
            // The hat has to sit over the back hair on turnaround/back-facing frames, otherwise
            // the hair ellipse (which covers the whole head) hides the cap completely.
            draw_equips(Clothing::Layer::BACK_CAP);
            draw_equips(Clothing::Layer::BACK_CAP_OVER_HAIR);
            draw_equips(Clothing::Layer::BACK_SHIELD);
            draw_equips(Clothing::Layer::BACK_WEAPON_OVER_SHIELD);
            draw_equips(Clothing::Layer::BACK_WING);
            hair_->draw(interstance,
                        Hair::Layer::BACK_OVER_CAPE,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::CAP_BACK_HAIR_OVER_CAPE);
            draw_equips(Clothing::Layer::WEAPON_BELOW_BODY);
            hair_->draw(interstance, Hair::Layer::BELOW_BODY, interframe, args);
            hair_->draw(interstance,
                        Hair::Layer::HAIR_BELOW_HEAD,
                        interframe,
                        args);
            hair_->draw(interstance,
                        Hair::Layer::BACK_OVER_HEAD,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::CAPE_BELOW_BODY);
            draw_equips(Clothing::Layer::MAIL_CHEST_BELOW_BODY);
            draw_equips(Clothing::Layer::SHIELD_BELOW_BODY);
            draw_equips(Clothing::Layer::CAP_BELOW_BODY);
            draw_equips(Clothing::Layer::GLOVE_BELOW_BODY);
            draw_equips(Clothing::Layer::GLOVE_WRIST_BELOW_BODY);
            body_->draw(interstance, Body::Layer::BODY, interframe, args);
            draw_equips(Clothing::Layer::GLOVE_OVER_BODY);
            draw_equips(Clothing::Layer::MAIL_CHEST_BELOW_PANTS);
            draw_equips(Clothing::Layer::PANTS_BELOW_SHOES);
            draw_equips(Clothing::Layer::SHOES);
            if (equips_.get_equip(EquipSlot::Id::BOTTOM) == 0) {
                draw_equips(Clothing::Layer::PANTS_DEFAULT);
            }
            draw_equips(Clothing::Layer::PANTS);
            draw_equips(Clothing::Layer::MAIL_CHEST_OVER_PANTS);
            draw_equips(Clothing::Layer::SHOES_OVER_PANTS);
            draw_equips(Clothing::Layer::PANTS_OVER_SHOES_BELOW_MAIL_CHEST);
            draw_equips(Clothing::Layer::SHOES_TOP);
            if (equips_.has_overall()) {
                draw_equips(Clothing::Layer::MAIL);
            } else {
                if (equips_.get_equip(EquipSlot::Id::TOP) == 0) {
                    draw_equips(Clothing::Layer::TOP_DEFAULT);
                }
                draw_equips(Clothing::Layer::TOP);
            }
            draw_equips(Clothing::Layer::PANTS_OVER_MAIL_CHEST);
            draw_equips(Clothing::Layer::MAIL_CHEST_OVER_HIGHEST);
            draw_equips(Clothing::Layer::WRIST_OVER_BODY);
            draw_equips(Clothing::Layer::MAIL_CHEST_TOP);
            draw_equips(Clothing::Layer::WEAPON_OVER_BODY);
            body_->draw(interstance,
                        Body::Layer::ARM_BELOW_HEAD,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::MAIL_ARM_BELOW_HEAD);
            body_->draw(interstance,
                        Body::Layer::ARM_BELOW_HEAD_OVER_MAIL,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::GLOVE_BELOW_HEAD);
            draw_equips(Clothing::Layer::MAIL_ARM_BELOW_HEAD_OVER_MAIL_CHEST);
            draw_equips(Clothing::Layer::GLOVE_WRIST_BELOW_HEAD);
            draw_equips(Clothing::Layer::WEAPON_OVER_ARM_BELOW_HEAD);
            draw_equips(Clothing::Layer::SHIELD_BELOW_ARM);
            draw_equips(Clothing::Layer::SHIELD);
            // Base/zmap.img order: weapon (52) sits behind arm (51), and the front hair
            // layers (hair 34, hairOverHead 30) sit in front of the arm, so side-hair
            // strands draw over the shoulder/arm while the hand baked into the arm
            // canvas still grips over a one-handed weapon.
            draw_equips(Clothing::Layer::WEAPON);
            if (weapon_over_glove_below_hand && !alert_shield && !weapon_hidden_) {
                equips_.draw(EquipSlot::Id::WEAPON,
                             interstance,
                             Clothing::Layer::WEAPON_OVER_GLOVE,
                             interframe,
                             args);
            }
            body_->draw(interstance, Body::Layer::ARM, interframe, args);
            draw_equips(Clothing::Layer::GLOVE);
            draw_equips(Clothing::Layer::MAILARM);
            draw_equips(Clothing::Layer::WRIST);
            draw_equips(Clothing::Layer::CAPE);
            body_->draw(interstance, Body::Layer::HEAD, interframe, args);
            hair_->draw(interstance, Hair::Layer::SHADE, interframe, args);
            // FACE_ACC items are keyed by expression, not by stance, so the
            // below-face layer has to land before the face itself.
            draw_equips(Clothing::Layer::FACE_ACC_BELOW_FACE);
            if (body_->is_face_visible(interstance, interframe)) {
                face_->draw(interexpression, interexpframe, faceargs);
            }
            body_->draw(interstance, Body::Layer::EARS, interframe, args);
            draw_equips(Clothing::Layer::FACE_ACC_OVER_FACE_BELOW_CAP);
            draw_equips(Clothing::Layer::CAP_BELOW_ACC);
            draw_equips(Clothing::Layer::EARRINGS);
            draw_equips(Clothing::Layer::CAP_ACC_BELOW_FACE_ACC);
            draw_equips(Clothing::Layer::FACE_ACC);
            draw_equips(Clothing::Layer::EYE_ACC);
            // A cap covering the crown (H1) replaces the front/top hair, and a full
            // helmet (H1-H5) hides all of it; without that the front hair layer,
            // which is where ponytail styles keep their tail, pokes out of the cap.
            const CharEquips::CapType captype = equips_.getcaptype();
            if (captype != CharEquips::CapType::FULL_COVER) {
                hair_->draw(interstance, Hair::Layer::DEFAULT, interframe, args);
            }
            draw_equips(Clothing::Layer::CAP);
            draw_equips(Clothing::Layer::CAP_ACCESSORY);
            draw_equips(Clothing::Layer::EYE_ACC_OVER_CAP);
            if (captype == CharEquips::CapType::NONE
                || captype == CharEquips::CapType::HEADBAND) {
                hair_->draw(interstance, Hair::Layer::OVER_HEAD, interframe, args);
            }
            body_->draw(interstance,
                        Body::Layer::EARS_OVER_HAIR,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::CAP_OVER_HAIR);
            draw_equips(Clothing::Layer::FACE_ACC_OVER_CAP);
            draw_equips(Clothing::Layer::WEAPON_BELOW_ARM);
            body_->draw(interstance,
                        Body::Layer::ARM_OVER_HAIR_BELOW_WEAPON,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::MAIL_ARM_OVER_HAIR_BELOW_WEAPON);
            body_->draw(interstance,
                        Body::Layer::ARM_OVER_HAIR,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::GLOVE_BELOW_MAIL_ARM);
            draw_equips(Clothing::Layer::MAIL_ARM_OVER_HAIR);
            draw_equips(Clothing::Layer::GLOVE_WRIST_BELOW_MAIL_ARM);
            draw_equips(Clothing::Layer::WEAPON_OVER_ARM);
            body_->draw(interstance,
                        Body::Layer::HAND_BELOW_WEAPON,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::GLOVE_BELOW_WEAPON);
            draw_equips(Clothing::Layer::GLOVE_WRIST_BELOW_WEAPON);
            draw_equips(Clothing::Layer::SHIELD_OVER_HAIR);
            draw_equips(Clothing::Layer::WEAPON_OVER_HAND);
            body_->draw(interstance, Body::Layer::HAND_OVER_HAIR, interframe, args);
            draw_equips(Clothing::Layer::GLOVE_OVER_HAIR);
            draw_equips(Clothing::Layer::WRIST_OVER_HAIR);
            draw_equips(Clothing::Layer::WEAPON_OVER_GLOVE);
            body_->draw(interstance,
                        Body::Layer::HAND_OVER_WEAPON,
                        interframe,
                        args);
            draw_equips(Clothing::Layer::CAPE_OVER_HEAD);
            draw_equips(Clothing::Layer::WEAPON_WRIST_OVER_GLOVE);
            draw_equips(Clothing::Layer::SHIELD_OVER_HAND);

            if (alert_shield && !weapon_hidden_) {
                equips_.draw(EquipSlot::Id::WEAPON,
                             interstance,
                             Clothing::Layer::WEAPON_OVER_SHIELD,
                             interframe,
                             args);
            }
        }
    }

    void CharLook::draw(const DrawArgument &args,
                        float alpha,
                        bool force_flip) const {
        if (!body_ || !hair_ || !face_) {
            return;
        }

        Point<int16_t> acmove;
        float action_angle = 0.0f;
        bool pose_flip = force_flip ? true : flip_;

        if (action_ && !pose_pinned_) {
            acmove = action_move_.get(alpha);
            const bool action_flipped = action_flip_.get(alpha);

            // Body-action `move` is authored in the unflipped (left-facing) art frame;
            // mirror it with the pose so recoil/lunge keeps its authored direction. A
            // fixed-orientation preview forces the pose right-facing even on flipped frames,
            // so there the frame flip reverses whether `move` is mirrored.
            const bool mirror_move =
                force_flip ? !action_flipped : flip_;
            if (mirror_move) {
                acmove.set_x(static_cast<int16_t>(-acmove.x()));
            }

            // Frame-level `flip` mirrors just that pose (turnaround punches, alternating
            // swing directions). It combines with the facing direction, not replaces it.
            // A fixed-orientation preview keeps facing right instead of blinking mirrored.
            if (!force_flip) {
                pose_flip = flip_ ^ action_flipped;
            }

            // Body-action `rotate` turns the whole figure about the character anchor, which is
            // how skill actions like Somersault Kick's backflip tumble. Mirroring the pose
            // flips the visual direction the same way it does for `move`.
            const int16_t rotate = action_rotate_.get(alpha);
            if (rotate != 0) {
                constexpr float DEG_TO_RAD = 3.14159265358979323846f / 180.0f;
                action_angle = static_cast<float>(rotate) * DEG_TO_RAD;
                if (pose_flip) {
                    action_angle = -action_angle;
                }
            }
        }

        DrawArgument relargs = {acmove, pose_flip};
        DrawArgument lookargs = relargs + args;
        if (action_angle != 0.0f) {
            lookargs = lookargs.with_rotation_about_center(action_angle);
        }

        Stance::Id interstance = pose_pinned_
                                     ? Stance::Id::SIT
                                     : stance_.get(alpha);
        Expression::Id interexpression = expression_.get(alpha);
        uint8_t interframe = pose_pinned_ ? 0 : st_frame_.get(alpha);
        uint8_t interexpframe = exp_frame_.get(alpha);

        switch (pose_pinned_ ? Stance::Id::NONE : interstance) {
            case Stance::Id::STAND1:
            case Stance::Id::STAND2:
                if (alerted_) {
                    // Attack stances already resolve to ALERT through the action
                    // itself; this only redirects the idle breathing stand. The
                    // relaxed stand1 shield art is tagged shieldBelowBody, so
                    // using it here buried the shield under the face and hands
                    // for the whole post-attack window. The alert frames are
                    // routed to SHIELD_OVER_HAND and the weapon is then drawn
                    // on top of them.
                    interstance = Stance::Id::ALERT;
                }

                break;
        }

        draw(lookargs,
             interstance,
             interexpression,
             interframe,
             interexpframe);
    }

    void CharLook::draw(Point<int16_t> position,
                        bool flipped,
                        Stance::Id interstance,
                        Expression::Id interexpression) const {
        draw(position, flipped, interstance, interexpression, 0);
    }

    void CharLook::draw(Point<int16_t> position,
                        bool flipped,
                        Stance::Id interstance,
                        Expression::Id interexpression,
                        uint8_t frame) const {
        interstance = equips_.adjust_stance(interstance);
        draw({position, flipped}, interstance, interexpression, frame, 0);
    }

    void CharLook::draw_ghost(Point<int16_t> position,
                              bool flipped,
                              const Body::GhostFrame &ghost,
                              Expression::Id expression,
                              uint8_t expframe,
                              float opacity) const {
        if (!body_ || !hair_ || !face_) {
            return;
        }

        const DrawArgument args{position, flipped, opacity};

        // 幽灵身体：画布自带 origin，直接锚在给定位置。
        ghost.texture.draw(args);

        // 头部按站立姿态的几何位置画（头发/帽子/脸等都按该姿态的偏移排好），再把整套头部
        // 平移到幽灵身体的脖子处，让角色的头接在幽灵身上。neck 是画布本地坐标的偏移，
        // 镜像翻转时 x 分量也要反过来。
        constexpr uint8_t HEAD_FRAME = 0;
        const Stance::Id stance = equips_.adjust_stance(Stance::Id::STAND1);
        Point<int16_t> delta =
            ghost.neck - draw_info_.get_neck_position(stance, HEAD_FRAME);

        if (flipped) {
            delta.set_x(static_cast<int16_t>(-delta.x()));
        }

        draw_head_assembly(args + delta,
                           stance,
                           expression,
                           HEAD_FRAME,
                           expframe);
    }

    void CharLook::draw_head_assembly(const DrawArgument &args,
                                      Stance::Id stance,
                                      Expression::Id expression,
                                      uint8_t frame,
                                      uint8_t expframe) const {
        const Point<int16_t> faceshift = draw_info_.get_face_pos(stance, frame);
        const DrawArgument faceargs =
            args + DrawArgument{faceshift, false, Point<int16_t>{}};

        auto draw_head_equips = [&](Clothing::Layer layer) {
            equips_.draw(EquipSlot::Id::HAT, stance, layer, frame, args);
            equips_.draw(EquipSlot::Id::EARACC, stance, layer, frame, args);
            equips_.draw(EquipSlot::Id::EYE_ACC, stance, layer, frame, args);
            equips_.draw(EquipSlot::Id::FACE, stance, layer, 0, faceargs);
        };

        // 与普通绘制相同的由后到前顺序，只保留头部相关图层。
        hair_->draw(stance, Hair::Layer::BACK_BELOW_HEAD, frame, args);
        draw_head_equips(Clothing::Layer::BACK_CAP_ACCESSORY);
        draw_head_equips(Clothing::Layer::BACK_EARRINGS);
        hair_->draw(stance, Hair::Layer::BELOW_CAP, frame, args);
        draw_head_equips(Clothing::Layer::CAP_BACK_HAIR_BELOW_CAP);
        hair_->draw(stance, Hair::Layer::BACK, frame, args);
        draw_head_equips(Clothing::Layer::CAP_BACK_HAIR);
        draw_head_equips(Clothing::Layer::BACK_CAP);
        draw_head_equips(Clothing::Layer::BACK_CAP_OVER_HAIR);
        hair_->draw(stance, Hair::Layer::BACK_OVER_CAPE, frame, args);
        draw_head_equips(Clothing::Layer::CAP_BACK_HAIR_OVER_CAPE);
        hair_->draw(stance, Hair::Layer::BELOW_BODY, frame, args);
        hair_->draw(stance, Hair::Layer::HAIR_BELOW_HEAD, frame, args);
        hair_->draw(stance, Hair::Layer::BACK_OVER_HEAD, frame, args);
        draw_head_equips(Clothing::Layer::CAP_BELOW_BODY);

        body_->draw(stance, Body::Layer::HEAD, frame, args);
        hair_->draw(stance, Hair::Layer::SHADE, frame, args);
        // FACE_ACC 按表情而不是姿态索引，低于脸的图层要排到脸之前。
        draw_head_equips(Clothing::Layer::FACE_ACC_BELOW_FACE);
        if (body_->is_face_visible(stance, frame)) {
            face_->draw(expression, expframe, faceargs);
        }
        body_->draw(stance, Body::Layer::EARS, frame, args);
        draw_head_equips(Clothing::Layer::FACE_ACC_OVER_FACE_BELOW_CAP);
        draw_head_equips(Clothing::Layer::CAP_BELOW_ACC);
        draw_head_equips(Clothing::Layer::EARRINGS);
        draw_head_equips(Clothing::Layer::CAP_ACC_BELOW_FACE_ACC);
        draw_head_equips(Clothing::Layer::FACE_ACC);
        draw_head_equips(Clothing::Layer::EYE_ACC);

        const CharEquips::CapType captype = equips_.getcaptype();
        if (captype != CharEquips::CapType::FULL_COVER) {
            hair_->draw(stance, Hair::Layer::DEFAULT, frame, args);
        }
        draw_head_equips(Clothing::Layer::CAP);
        draw_head_equips(Clothing::Layer::CAP_ACCESSORY);
        draw_head_equips(Clothing::Layer::EYE_ACC_OVER_CAP);
        if (captype == CharEquips::CapType::NONE
            || captype == CharEquips::CapType::HEADBAND) {
            hair_->draw(stance, Hair::Layer::OVER_HEAD, frame, args);
        }
        body_->draw(stance, Body::Layer::EARS_OVER_HAIR, frame, args);
        draw_head_equips(Clothing::Layer::CAP_OVER_HAIR);
        draw_head_equips(Clothing::Layer::FACE_ACC_OVER_CAP);
    }

    void CharLook::collect_textures(std::vector<const Texture *> &textures) const {
        if (body_) {
            body_->collect_textures(textures);
        }

        if (hair_) {
            hair_->collect_textures(textures);
        }

        if (face_) {
            face_->collect_textures(textures);
        }

        equips_.collect_textures(textures);
    }

    bool CharLook::update(uint16_t timestep) {
        // The alerted (combat) timer runs on real time and has to tick every frame. It used to sit
        // below the timestep==0 early-return, so a character hanging still on a rope or ladder -
        // whose stance speed comes from vspeed and is zero there - never decremented it. The combat
        // state, and the block it puts on changing equipment, then stayed on permanently.
        alerted_.update();

        if (timestep == 0) {
            stance_.normalize();
            st_frame_.normalize();
            action_move_.normalize();
            action_rotate_.normalize();
            action_flip_.normalize();
            expression_.normalize();
            exp_frame_.normalize();
            return false;
        }

        bool aniend = false;

        if (action_ == nullptr) {
            const Stance::Id st = stance_.get();
            uint16_t delay = get_delay(st, st_frame_.get());
            uint16_t delta = delay - st_elapsed_;

            if (timestep >= delta) {
                st_elapsed_ = timestep - delta;

                uint8_t nextframe = getnextframe(st, st_frame_.get());
                float threshold = static_cast<float>(delta) / timestep;
                st_frame_.next(nextframe, threshold);

                if (attack_sound_pending_
                    && st_frame_.get() >= attack_sound_frame_) {
                    attack_sound_pending_ = false;
                    attack_sound_.play(attack_sound_volume_);
                }

                if (st_frame_ == 0) {
                    aniend = true;
                }
            } else {
                stance_.normalize();
                st_frame_.normalize();

                st_elapsed_ += timestep;
            }
        } else {
            uint16_t delay = action_->get_delay();
            uint16_t delta = delay - st_elapsed_;

            if (timestep >= delta) {
                st_elapsed_ = timestep - delta;
                actframe_ = draw_info_.next_action_frame(actionstr_, actframe_);

                if (actframe_ == 0 && loop_action_) {
                    action_ = draw_info_.get_action(actionstr_, 0);

                    if (action_ != nullptr) {
                        actframe_ = 0;
                        stance_.set(action_->get_stance());
                        st_frame_.set(action_->get_frame());
                        action_move_.set(action_->get_move());
                        action_rotate_.set(action_->get_rotate());
                        action_flip_.set(action_->is_flipped());
                    } else {
                        aniend = true;
                        loop_action_ = false;
                        actionstr_ = "";
                        action_move_.set(Point<int16_t>());
                        action_rotate_.set(0);
                        action_flip_.set(false);
                        set_stance(Stance::Id::STAND1);
                    }
                } else if (actframe_ > 0) {
                    action_ = draw_info_.get_action(actionstr_, actframe_);

                    float threshold = static_cast<float>(delta) / timestep;
                    stance_.next(action_->get_stance(), threshold);
                    st_frame_.next(action_->get_frame(), threshold);
                    action_move_.next(action_->get_move(), threshold);
                    action_rotate_.next(action_->get_rotate(), threshold);
                    action_flip_.next(action_->is_flipped(), threshold);
                } else {
                    aniend = true;
                    action_ = nullptr;
                    actionstr_ = "";
                    action_move_.set(Point<int16_t>());
                    action_rotate_.set(0);
                    action_flip_.set(false);
                    set_stance(Stance::Id::STAND1);
                }
            } else {
                stance_.normalize();
                st_frame_.normalize();
                action_move_.normalize();
                action_rotate_.normalize();
                action_flip_.normalize();

                st_elapsed_ += timestep;
            }
        }

        if (exp_hold_ > 0) {
            exp_hold_ = exp_hold_ > timestep
                            ? static_cast<uint16_t>(exp_hold_ - timestep)
                            : 0;

            if (exp_hold_ == 0 && expression_ != Expression::Id::DEFAULT) {
                expression_.next(Expression::Id::DEFAULT, 0.0f);
                exp_frame_.next(0, 0.0f);
                exp_elapsed_ = 0;
            }
        }

        uint16_t expdelay = face_->get_delay(expression_.get(), exp_frame_.get());
        uint16_t expdelta = expdelay - exp_elapsed_;

        if (timestep >= expdelta) {
            exp_elapsed_ = timestep - expdelta;

            uint8_t nextexpframe =
                    face_->nextframe(expression_.get(), exp_frame_.get());
            float fcthreshold = static_cast<float>(expdelta) / timestep;
            exp_frame_.next(nextexpframe, fcthreshold);

            if (exp_frame_ == 0) {
                const bool idle_still =
                        action_ == nullptr
                        && (stance_ == Stance::Id::STAND1
                            || stance_ == Stance::Id::STAND2);

                if (expression_ == Expression::Id::DEFAULT) {
                    exp_elapsed_ = 0;

                    if (idle_still) {
                        blink_repeats_ = randomizer_.next_bool() ? 2 : 1;
                        expression_.next(Expression::Id::BLINK, fcthreshold);
                    }
                } else if (exp_hold_ > 0) {
                    expression_.normalize();
                } else if (expression_ == Expression::Id::BLINK
                           && blink_repeats_ > 1 && idle_still) {
                    --blink_repeats_;
                    exp_elapsed_ = 0;
                    expression_.normalize();
                    exp_frame_.normalize();
                } else {
                    blink_repeats_ = 0;
                    expression_.next(Expression::Id::DEFAULT, fcthreshold);
                }
            }
        } else {
            expression_.normalize();
            exp_frame_.normalize();

            exp_elapsed_ += timestep;
        }

        return aniend;
    }

    void CharLook::set_body(int32_t skin_id) {
        skin_id_ = skin_id;
        const int32_t key = (skin_id << 3) | ear_;
        auto iter = body_types_.find(key);

        if (iter == body_types_.end()) {
            iter = body_types_
                    .emplace(std::piecewise_construct,
                             std::forward_as_tuple(key),
                             std::forward_as_tuple(skin_id,
                                                   draw_info_,
                                                   ear_))
                    .first;
        }

        body_ = &iter->second;
    }

    void CharLook::set_ear(uint8_t ear) {
        ear_ = ear < 4 ? ear : 0;
        set_body(skin_id_);
    }

    void CharLook::set_hair(int32_t hair_id) {
        auto iter = hair_styles_.find(hair_id);

        if (iter == hair_styles_.end()) {
            iter = hair_styles_
                    .emplace(std::piecewise_construct,
                             std::forward_as_tuple(hair_id),
                             std::forward_as_tuple(hair_id, draw_info_))
                    .first;
        }

        hair_ = &iter->second;
    }

    void CharLook::set_face(int32_t face_id) {
        auto iter = face_types_.find(face_id);

        if (iter == face_types_.end()) {
            iter = face_types_.emplace(face_id, face_id).first;
        }

        face_ = &iter->second;
    }

    void CharLook::updatetwohanded() {
        Stance::Id basestance = Stance::baseof(stance_.get());
        set_stance(basestance);
    }

    void CharLook::add_equip(int32_t itemid) {
        equips_.add_equip(itemid, draw_info_);
        updatetwohanded();
    }

    void CharLook::add_default_equip(int32_t itemid) {
        equips_.add_default_equip(itemid, draw_info_);
    }

    void CharLook::remove_equip(EquipSlot::Id slot) {
        equips_.remove_equip(slot);

        if (slot == EquipSlot::Id::WEAPON) {
            updatetwohanded();
        }
    }

    void CharLook::attack(bool degenerate) {
        int32_t weapon_id = equips_.get_weapon();

        if (weapon_id <= 0) {
            return;
        }

        const WeaponData &weapon = WeaponData::get(weapon_id);

        uint8_t attacktype = weapon.get_attack();

        if (attacktype == 9 && !degenerate) {
            stance_.set(Stance::Id::SHOT);
            set_action("handgun");
        } else {
            stance_.set(getattackstance(attacktype, degenerate));
            st_frame_.set(0);
            st_elapsed_ = 0;
        }

        // The windup is frame 0, so playing here would put the swing sound ahead of the swing.
        // Char::set_afterimage arms it on the frame the afterimage starts, which is the same frame
        // Char::get_attackdelay times the damage to.
        attack_sound_ = weapon.get_usesound(degenerate);
        attack_sound_pending_ = false;
        attack_sound_volume_ = 1.0f;
    }

    void CharLook::set_attack_sound_frame(uint8_t frame, float sound_volume) {
        if (sound_volume <= 0.0f) {
            // The skill is audible through its own sample, so this swing has no weapon sound
            // at all. Dropping the sample too keeps replay_attack_sound() silent for a later
            // projectile of the same swing instead of letting only that one whoosh through.
            attack_sound_ = Sound();
            attack_sound_pending_ = false;
            attack_sound_volume_ = 1.0f;
            return;
        }

        // No afterimage means no windup to wait for: get_attackdelay reports 0 for these too.
        if (frame == 0) {
            attack_sound_volume_ = sound_volume;
            attack_sound_.play(sound_volume);
            return;
        }

        attack_sound_frame_ = frame;
        attack_sound_volume_ = sound_volume;
        attack_sound_pending_ = true;
    }

    void CharLook::replay_attack_sound() const {
        attack_sound_.play(attack_sound_volume_);
    }

    void CharLook::attack(Stance::Id newstance) {
        if (action_ || newstance == Stance::Id::NONE) {
            return;
        }

        switch (newstance) {
            case Stance::Id::SHOT:
                set_action("handgun");
                break;
            default:
                set_stance(newstance);
                break;
        }
    }

    void CharLook::set_stance(Stance::Id newstance) {
        if (action_ || newstance == Stance::Id::NONE) {
            return;
        }

        Stance::Id adjstance = equips_.adjust_stance(newstance);

        if (stance_ != adjstance) {
            stance_.set(adjstance);
            st_frame_.set(0);
            st_elapsed_ = 0;
            stand_step_ = 1;
            attack_sound_pending_ = false;
            attack_sound_volume_ = 1.0f;
        }
    }

    void CharLook::set_pose_pinned(bool pinned) {
        pose_pinned_ = pinned;
    }

    void CharLook::set_weapon_hidden(bool hidden) {
        weapon_hidden_ = hidden;
    }

    static const std::array<std::vector<Stance::Id>, 10> degen_stances = {
        {{Stance::Id::NONE},
         {Stance::Id::NONE},
         {Stance::Id::NONE},
         {Stance::Id::SWINGT1, Stance::Id::SWINGT3},
         {Stance::Id::SWINGT1, Stance::Id::STABT1},
         {Stance::Id::NONE},
         {Stance::Id::NONE},
         // A claw's afterimage (swordOL) has no T-stance hitboxes; its melee swing picks
         // at random among the throw's slashes and the jab stabs.
         {Stance::Id::STABO1, Stance::Id::STABO2,
          Stance::Id::SWINGO1, Stance::Id::SWINGO2},
         // Knuckle plain swings use the two stab frames its afterimage is authored for.
         {Stance::Id::STABO1, Stance::Id::STABO2},
         // A gun's afterimage has no polearm/sword stances, only the two-handed swing
         // frames authored for its melee butt-strike.
         {Stance::Id::SWINGT1, Stance::Id::SWINGT2, Stance::Id::SWINGT3}}};

    Rectangle<int16_t> CharLook::get_degenerate_range() const {
        int32_t weapon_id = equips_.get_weapon();

        if (weapon_id <= 0) {
            return Rectangle<int16_t>();
        }

        const WeaponData &weapon = WeaponData::get(weapon_id);
        uint8_t attacktype = weapon.get_attack();

        std::vector<Stance::Id> stances;
        if (stance_ == Stance::Id::PRONE) {
            stances.push_back(Stance::Id::PRONESTAB);
        } else if (attacktype > 0 && attacktype < degen_stances.size()) {
            stances = degen_stances[attacktype];
        }

        int16_t weapon_level =
                weapon.get_equipdata().get_reqstat(MapleStat::Id::LEVEL);

        // Bow/crossbow swings share one usable band, so their variants intersect. Claw and
        // gun swings pick randomly among variants whose reaches differ - some start at the
        // feet, others can end at them - so the close-range test and the melee hit must
        // cover whichever one is drawn.
        const bool cover_all = weapon.get_type() == Weapon::CLAW
                               || weapon.get_type() == Weapon::GUN;

        Rectangle<int16_t> range;
        bool have = false;

        for (Stance::Id stance : stances) {
            Afterimage afterimage(0, weapon.get_afterimage(),
                                  Stance::names[stance], weapon_level);
            Rectangle<int16_t> part = afterimage.get_range();

            if (part.empty()) {
                continue;
            }

            if (!have) {
                range = part;
                have = true;
            } else if (cover_all) {
                range = Rectangle<int16_t>(std::min(range.left(), part.left()),
                                           std::max(range.right(), part.right()),
                                           std::min(range.top(), part.top()),
                                           std::max(range.bottom(), part.bottom()));
            } else {
                range = Rectangle<int16_t>(std::max(range.left(), part.left()),
                                           std::min(range.right(), part.right()),
                                           std::max(range.top(), part.top()),
                                           std::min(range.bottom(), part.bottom()));
            }
        }

        if (!have || range.left() > range.right() || range.top() > range.bottom()) {
            return Rectangle<int16_t>();
        }

        return range;
    }

    Stance::Id CharLook::getattackstance(uint8_t attack, bool degenerate) const {
        if (stance_ == Stance::Id::PRONE) {
            return Stance::Id::PRONESTAB;
        }

        enum Attack {
            NONE = 0,
            S1A1M1D = 1,
            SPEAR = 2,
            BOW = 3,
            CROSSBOW = 4,
            S2A2M2 = 5,
            WAND = 6,
            CLAW = 7,
            KNUCKLE = 8,
            GUN = 9,
            NUM_ATTACKS
        };

        static const std::array<std::vector<Stance::Id>, NUM_ATTACKS>
                attack_stances = {{{Stance::Id::NONE},
                                   {Stance::Id::STABO1,
                                    Stance::Id::STABO2,
                                    Stance::Id::SWINGO1,
                                    Stance::Id::SWINGO2,
                                    Stance::Id::SWINGO3},
                                   {Stance::Id::STABT1, Stance::Id::SWINGP1},
                                   {Stance::Id::SHOOT1},
                                   {Stance::Id::SHOOT2},
                                   {Stance::Id::STABO1,
                                    Stance::Id::STABO2,
                                    Stance::Id::SWINGT1,
                                    Stance::Id::SWINGT2,
                                    Stance::Id::SWINGT3},
                                   {Stance::Id::SWINGO1, Stance::Id::SWINGO2},
                                   {Stance::Id::SWINGO1, Stance::Id::SWINGO2},
                                   {Stance::Id::STABO1, Stance::Id::STABO2},
                                   {Stance::Id::SHOT}}};

        if (attack <= Attack::NONE || attack >= Attack::NUM_ATTACKS) {
            return Stance::Id::STAND1;
        }

        const auto &stances =
                degenerate ? degen_stances[attack] : attack_stances[attack];

        if (stances.empty()) {
            return Stance::Id::STAND1;
        }

        size_t index = randomizer_.next_int(stances.size());

        return stances[index];
    }

    uint16_t CharLook::get_delay(Stance::Id st, uint8_t fr) const {
        return draw_info_.get_delay(st, fr);
    }

    uint8_t CharLook::getnextframe(Stance::Id st, uint8_t fr) {
        if (st == Stance::Id::STAND1 || st == Stance::Id::STAND2) {
            const uint8_t last = draw_info_.get_last_frame(st);

            if (last > 0) {
                if (stand_step_ == 1 && fr >= last) {
                    stand_step_ = -1;
                } else if (stand_step_ == -1 && fr == 0) {
                    stand_step_ = 1;
                }

                return static_cast<uint8_t>(fr + stand_step_);
            }
        }

        return draw_info_.next_frame(st, fr);
    }

    void CharLook::set_expression(Expression::Id newexpression) {
        exp_hold_ = 0;
        apply_expression(newexpression);
    }

    void CharLook::set_emote(Expression::Id emote) {
        exp_hold_ = EMOTE_EXPRESSION_DURATION;
        apply_expression(emote);
    }

    void CharLook::apply_expression(Expression::Id newexpression) {
        if (expression_ != newexpression) {
            expression_.set(newexpression);
            exp_frame_.set(0);

            exp_elapsed_ = 0;
            blink_repeats_ = 0;
        }
    }

    void CharLook::set_action(const std::string &acstr) {
        loop_action_ = false;

        if (acstr == actionstr_ || acstr.empty()) {
            return;
        }

        if (Stance::Id ac_stance = Stance::by_string(acstr)) {
            set_stance(ac_stance);
        } else {
            action_ = draw_info_.get_action(acstr, 0);

            if (action_) {
                actframe_ = 0;
                st_elapsed_ = 0;
                actionstr_ = acstr;

                stance_.set(action_->get_stance());
                st_frame_.set(action_->get_frame());
                action_move_.set(action_->get_move());
                action_rotate_.set(action_->get_rotate());
                action_flip_.set(action_->is_flipped());
            }
        }
    }

    void CharLook::set_looping_action(const std::string &acstr) {
        if (acstr.empty()) {
            return;
        }

        set_action(acstr);
        loop_action_ = action_ != nullptr;
    }

    void CharLook::stop_looping_action() {
        if (!loop_action_) {
            return;
        }

        loop_action_ = false;
        action_ = nullptr;
        actionstr_ = "";
        actframe_ = 0;
        action_move_.set(Point<int16_t>());
        action_rotate_.set(0);
        action_flip_.set(false);
        set_stance(Stance::Id::STAND1);
        st_frame_.set(0);
        st_elapsed_ = 0;
    }

    void CharLook::clear_action() {
        loop_action_ = false;
        action_ = nullptr;
        actionstr_ = "";
        actframe_ = 0;
        action_move_.set(Point<int16_t>());
        action_rotate_.set(0);
        action_flip_.set(false);
    }

    const std::string &CharLook::get_action() const {
        return actionstr_;
    }

    Point<int16_t> CharLook::get_navel() const {
        Point<int16_t> navel;
        if (pose_pinned_) {
            navel = draw_info_.get_body_position(Stance::Id::SIT, 0);
        } else {
            navel = draw_info_.get_body_position(stance_.get(), st_frame_.get());
        }
        if (navel.x() == 0 && navel.y() == 0) {
            navel = draw_info_.get_body_position(Stance::Id::STAND1, 0);
        }
        return navel;
    }

    void CharLook::set_direction(bool f) {
        flip_ = f;
    }

    bool CharLook::get_direction() const {
        return flip_;
    }

    void CharLook::set_alerted(int64_t millis) {
        if (millis <= 0) {
            alerted_ = false;
            return;
        }

        alerted_.set_for(millis);
    }

    bool CharLook::get_alerted() const {
        return (bool) alerted_;
    }

    bool CharLook::is_twohanded(Stance::Id st) const {
        switch (st) {
            case Stance::Id::STAND1:
            case Stance::Id::WALK1:
                return false;
            case Stance::Id::STAND2:
            case Stance::Id::WALK2:
                return true;
            default:
                return equips_.is_twohanded();
        }
    }

    uint16_t CharLook::get_attackdelay(size_t no, uint8_t first_frame) const {
        if (action_) {
            return draw_info_.get_attack_delay(actionstr_, no);
        }
        uint16_t delay = 0;

        for (int frame = 0; frame < first_frame; frame++) {
            delay += get_delay(stance_.get(), frame);
        }

        return delay + static_cast<uint16_t>(no) * Constants::MULTI_HIT_SPREAD_MS;
    }

    uint16_t CharLook::get_pose_remaining_delay() const {
        if (action_) {
            const BodyAction *frame = draw_info_.get_action(actionstr_, actframe_);
            if (frame == nullptr) {
                return 0;
            }

            uint32_t total = frame->get_delay() > st_elapsed_
                ? frame->get_delay() - st_elapsed_ : 0;
            uint8_t next = draw_info_.next_action_frame(actionstr_, actframe_);
            for (int guard = 0; next != 0 && guard < 256; ++guard) {
                const BodyAction *sub = draw_info_.get_action(actionstr_, next);
                if (sub == nullptr) {
                    break;
                }
                total += sub->get_delay();
                next = draw_info_.next_action_frame(actionstr_, next);
            }
            return static_cast<uint16_t>(std::min<uint32_t>(total, 65535));
        }

        const Stance::Id stance = stance_.get();
        const uint16_t current = get_delay(stance, st_frame_.get());
        uint32_t total = current > st_elapsed_ ? current - st_elapsed_ : 0;
        uint8_t next = draw_info_.next_frame(stance, st_frame_.get());
        for (int guard = 0; next != 0 && guard < 256; ++guard) {
            total += get_delay(stance, next);
            next = draw_info_.next_frame(stance, next);
        }
        return static_cast<uint16_t>(std::min<uint32_t>(total, 65535));
    }

    uint8_t CharLook::get_frame() const {
        return st_frame_.get();
    }

    Stance::Id CharLook::get_stance() const {
        return stance_.get();
    }

    Expression::Id CharLook::get_expression() const {
        return expression_.get();
    }

    uint8_t CharLook::get_expression_frame() const {
        return exp_frame_.get();
    }

    int32_t CharLook::get_body_height() const {
        if (!body_) {
            return 0;
        }
        auto stance = stance_.get();
        if ((stance == Stance::Id::STAND1 || stance == Stance::Id::STAND2) && alerted_) {
            stance = Stance::Id::ALERT;
        }
        return body_->get_height(stance, st_frame_.get());
    }

    const Body *CharLook::get_body() const {
        return body_;
    }

    const Hair *CharLook::get_hair() const {
        return hair_;
    }

    const Face *CharLook::get_face() const {
        return face_;
    }

    const CharEquips &CharLook::get_equips() const {
        return equips_;
    }

    void CharLook::init() {
        draw_info_.init();
    }

    BodyDrawInfo CharLook::draw_info_;
    std::unordered_map<int32_t, Hair> CharLook::hair_styles_;
    std::unordered_map<int32_t, Face> CharLook::face_types_;
    std::unordered_map<int32_t, Body> CharLook::body_types_;
}  // namespace ms