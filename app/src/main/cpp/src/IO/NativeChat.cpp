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
#include "NativeChat.h"

#include <jni.h>

#include <android/log.h>

#include <algorithm>
#include <array>
#include <ctime>
#include <string>
#include <vector>

#include <imgwz/wz.hpp>

#include "../Audio/Audio.h"
#include "../Constants.h"
#include "../Gameplay/Stage.h"
#include "../Template/EnumMap.h"
#include "../Net/Packets/GameplayPackets.h"
#include "../Net/Packets/MessagingPackets.h"
#include "Gamepad.h"
#include "KeyAction.h"
#include "UIStrings.h"
#include "Window.h"
#include "glfm.h"

namespace ms {
    namespace {
        // Measured against the update tick rather than the wall clock: the cooldown is walked down
        // by Constants::TIMESTEP once per update, so this is real milliseconds as the loop keeps
        // them.
        //
        // Held long enough to repeat, a controller asks for the bound skill again every so often,
        // and each ask that the character can't grant drops the same red line - a skill short on mp
        // complained once every three ticks. The line says nothing new between one ask and the next,
        // so a message of a given kind is only allowed to appear this often. Taps still report: the
        // counter is cold the first time and the message that a single press earns is never
        // swallowed.
        constexpr time_t MESSAGE_COOLDOWN_ = 3'000;

        JavaVM *g_vm = nullptr;
        jclass g_class = nullptr;
        jmethodID g_show = nullptr;
        jmethodID g_hide = nullptr;
        jmethodID g_append = nullptr;
        jmethodID g_select_character = nullptr;
        jmethodID g_pending = nullptr;
        jmethodID g_take = nullptr;
        jmethodID g_focus = nullptr;
        jmethodID g_take_click = nullptr;
        jmethodID g_set_floating = nullptr;
        jmethodID g_set_faded = nullptr;
        jmethodID g_toggle_minimized = nullptr;
        jmethodID g_touched = nullptr;
        bool g_ready = false;
        bool g_wanted = false;
        bool g_shown = false;
        // The character whose chat history is to be loaded, and whether the window has been told
        // about it yet. The window can only be told once the activity's class has been resolved, so
        // a game entered before that has its binding held here and sent when the window opens.
        int32_t g_character_id = 0;
        bool g_character_bound = false;
        // Where the window stands relative to the interface, as the game last left it. The window
        // itself is the one that fades and gives its touches back; this is only kept so that a
        // controller held down does not ask for the same thing every frame.
        bool g_floating = true;
        // Whether the window was last asked to be at full strength. The screen's fade is stepped here
        // once at each end of it rather than every frame, because the window is a thing android
        // composites above the picture the fade works on and so cannot be carried along by it.
        bool g_faded = true;
        bool g_obscured = false;
        EnumMap<Messages::Type, time_t> g_cooldowns;
        std::array<std::vector<int32_t>, NativeChat::NUM_CATEGORIES> g_online_members;
        int32_t g_spouse_id = 0;
        bool g_spouse_online = false;

        JNIEnv *current_env() {
            if (!g_vm) {
                return nullptr;
            }

            JNIEnv *env = nullptr;

            if (g_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) == JNI_OK) {
                return env;
            }

            if (g_vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
                return env;
            }

            return nullptr;
        }

        // FindClass on a thread the VM never started cannot see app classes, so the window class is
        // reached through the activity's own loader - the same route the glyph rasterizer takes.
        jclass load_window_class(JNIEnv *env, ANativeActivity *activity) {
            jclass activity_class = env->GetObjectClass(activity->clazz);

            if (!activity_class) {
                return nullptr;
            }

            jmethodID get_class_loader =
                    env->GetMethodID(activity_class, "getClassLoader", "()Ljava/lang/ClassLoader;");
            env->DeleteLocalRef(activity_class);

            if (!get_class_loader) {
                env->ExceptionClear();
                return nullptr;
            }

            jobject class_loader = env->CallObjectMethod(activity->clazz, get_class_loader);

            if (!class_loader) {
                env->ExceptionClear();
                return nullptr;
            }

            jclass loader_class = env->GetObjectClass(class_loader);
            jmethodID load_class = env->GetMethodID(loader_class, "loadClass",
                                                    "(Ljava/lang/String;)Ljava/lang/Class;");
            env->DeleteLocalRef(loader_class);

            if (!load_class) {
                env->ExceptionClear();
                env->DeleteLocalRef(class_loader);
                return nullptr;
            }

            jstring name = env->NewStringUTF("openMapleClient.NativeChat");
            auto window = static_cast<jclass>(
                    env->CallObjectMethod(class_loader, load_class, name));

            env->DeleteLocalRef(name);
            env->DeleteLocalRef(class_loader);

            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                return nullptr;
            }

            return window;
        }

        bool resolve(ANativeActivity *activity) {
            if (g_class && g_show && g_hide && g_append && g_select_character && g_pending
                && g_take && g_focus && g_take_click && g_set_floating && g_set_faded
                && g_toggle_minimized && g_touched) {
                return true;
            }

            if (!activity || !activity->vm) {
                return false;
            }

            g_vm = activity->vm;
            JNIEnv *env = current_env();

            if (!env) {
                return false;
            }

            jclass local = load_window_class(env, activity);

            if (!local) {
                return false;
            }

            g_class = static_cast<jclass>(env->NewGlobalRef(local));
            env->DeleteLocalRef(local);

            g_show = env->GetStaticMethodID(g_class, "show",
                                            "(Ljava/lang/Object;FIIIIIIIII)V");
            g_hide = env->GetStaticMethodID(g_class, "hide", "()V");
            g_append = env->GetStaticMethodID(g_class, "append",
                                              "(IILjava/lang/String;)V");
            g_select_character = env->GetStaticMethodID(g_class, "selectCharacter",
                                                        "(Ljava/lang/Object;I)V");
            g_pending = env->GetStaticMethodID(g_class, "pending", "()I");
            g_take = env->GetStaticMethodID(g_class, "take", "([I)Ljava/lang/String;");
            g_focus = env->GetStaticMethodID(g_class, "focus", "(I)V");
            g_take_click = env->GetStaticMethodID(g_class, "takeClick", "()Z");
            g_set_floating = env->GetStaticMethodID(g_class, "setFloating", "(Z)V");
            g_set_faded = env->GetStaticMethodID(g_class, "setFaded", "(Z)V");
            g_toggle_minimized = env->GetStaticMethodID(g_class, "toggleMinimized", "()V");
            g_touched = env->GetStaticMethodID(g_class, "touched", "(II)Z");

            if (env->ExceptionCheck() || !g_show || !g_hide || !g_append
                || !g_select_character || !g_pending || !g_take || !g_focus
                || !g_take_click || !g_set_floating || !g_set_faded
                || !g_toggle_minimized || !g_touched) {
                __android_log_print(ANDROID_LOG_ERROR, "NativeChat",
                                    "JNI method lookup failed; chat window disabled");
                env->ExceptionClear();
                env->DeleteGlobalRef(g_class);
                g_class = nullptr;
                g_show = nullptr;
                g_hide = nullptr;
                g_append = nullptr;
                g_select_character = nullptr;
                g_pending = nullptr;
                g_take = nullptr;
                g_focus = nullptr;
                g_take_click = nullptr;
                g_set_floating = nullptr;
                g_set_faded = nullptr;
                g_toggle_minimized = nullptr;
                g_touched = nullptr;

                return false;
            }

            return true;
        }

        // The table holds components as floats and no alpha; the window wants one packed colour, and
        // opaque is the only alpha an interface colour has ever had.
        int32_t packed(Color::Name name) {
            const GLfloat *rgb = Color::colors[name];

            auto red = static_cast<int32_t>(rgb[0] * 255.0f + 0.5f);
            auto green = static_cast<int32_t>(rgb[1] * 255.0f + 0.5f);
            auto blue = static_cast<int32_t>(rgb[2] * 255.0f + 0.5f);

            return static_cast<int32_t>(0xFF000000) | (red << 16) | (green << 8) | blue;
        }

        int32_t to_pixels(float units, float px_per_unit) {
            return static_cast<int32_t>(units * px_per_unit + 0.5f);
        }

        Color::Name colored(NativeChat::LineType type) {
            switch (type) {
                case NativeChat::LineType::RED: return Color::Name::DARKRED;
                case NativeChat::LineType::BLUE: return Color::Name::MEDIUMBLUE;
                case NativeChat::LineType::YELLOW: return Color::Name::YELLOW;
                case NativeChat::LineType::GREEN: return Color::Name::GREEN;
                case NativeChat::LineType::LPARTY: return Color::Name::MEDIUMBLUE;
                case NativeChat::LineType::LGUILD: return Color::Name::VIOLET;
                case NativeChat::LineType::LALLIANCE: return Color::Name::ORANGE;
                case NativeChat::LineType::LSPOUSE: return Color::Name::CHARTREUSE;
                default: return Color::Name::WHITE;
            }
        }

        NativeChat::LineType chat_color(NativeChat::Category category) {
            switch (category) {
                case NativeChat::PARTY: return NativeChat::LineType::LPARTY;
                case NativeChat::FRIEND: return NativeChat::LineType::GREEN;
                case NativeChat::GUILD: return NativeChat::LineType::LGUILD;
                case NativeChat::ALLIANCE: return NativeChat::LineType::LALLIANCE;
                case NativeChat::SPOUSE: return NativeChat::LineType::LSPOUSE;
                default: return NativeChat::LineType::WHITE;
            }
        }

        bool has_online_peer(NativeChat::Category category) {
            const int32_t self = Stage::get().get_player().get_cid();
            const auto &members = g_online_members[category];

            for (int32_t id : members) {
                if (id != self) {
                    return true;
                }
            }

            return false;
        }

        const char *rejection(NativeChat::Category category) {
            switch (category) {
                case NativeChat::PARTY:
                    return has_online_peer(category)
                            ? nullptr
                            : UIStrings::Chat::NO_PARTY_MEMBERS;
                case NativeChat::FRIEND:
                    return has_online_peer(category)
                            ? nullptr
                            : UIStrings::Chat::NO_ONLINE_FRIENDS;
                case NativeChat::GUILD:
                    return has_online_peer(category)
                            ? nullptr
                            : UIStrings::Chat::NO_GUILD_MEMBERS;
                case NativeChat::ALLIANCE:
                    return has_online_peer(category)
                            ? nullptr
                            : UIStrings::Chat::NO_ALLIANCE_MEMBERS;
                case NativeChat::SPOUSE:
                    if (g_spouse_id <= 0) {
                        return UIStrings::Chat::NO_SPOUSE;
                    }
                    return g_spouse_online ? nullptr : UIStrings::Chat::SPOUSE_OFFLINE;
                default:
                    return nullptr;
            }
        }

        std::string trim_space(const std::string &text) {
            const auto start = text.find_first_not_of(" \t\r\n");

            if (start == std::string::npos) {
                return {};
            }

            const auto end = text.find_last_not_of(" \t\r\n");
            return text.substr(start, end - start + 1);
        }

        bool ascii_iequals(const std::string &a, const std::string &b) {
            if (a.size() != b.size()) {
                return false;
            }

            for (size_t i = 0; i < a.size(); ++i) {
                unsigned char ca = static_cast<unsigned char>(a[i]);
                unsigned char cb = static_cast<unsigned char>(b[i]);

                if (ca >= 'A' && ca <= 'Z') {
                    ca = ca - 'A' + 'a';
                }

                if (cb >= 'A' && cb <= 'Z') {
                    cb = cb - 'A' + 'a';
                }

                if (ca != cb) {
                    return false;
                }
            }

            return true;
        }

        bool alias_matches(const std::string &text, const std::string &aliases) {
            size_t start = 0;

            while (start <= aliases.size()) {
                size_t end = aliases.find_first_of("|/", start);

                if (end == std::string::npos) {
                    end = aliases.size();
                }

                size_t first = start;
                size_t last = end;

                while (first < last
                       && (aliases[first] == ' ' || aliases[first] == '\t')) {
                    ++first;
                }

                while (last > first
                       && (aliases[last - 1] == ' '
                           || aliases[last - 1] == '\t')) {
                    --last;
                }

                if (last > first
                    && ascii_iequals(aliases.substr(first, last - first), text)) {
                    return true;
                }

                if (end == aliases.size()) {
                    break;
                }

                start = end + 1;
            }

            return false;
        }

        uint8_t pet_level_for(const Inventory &inventory, const PetLook &look) {
            const int16_t slotmax =
                static_cast<int16_t>(inventory.get_slotmax(InventoryType::Id::CASH));
            uint8_t fallback = 1;
            bool have_fallback = false;

            for (int16_t slot = 1; slot <= slotmax; ++slot) {
                auto pet = inventory.get_pet(InventoryType::Id::CASH, slot);

                if (!pet) {
                    continue;
                }

                const Pet &data = pet->get();

                if (data.get_unique_id()
                    == static_cast<int64_t>(look.get_uniqueid())) {
                    const uint8_t level = data.get_level();
                    return level ? level : 1;
                }

                if (!have_fallback && data.get_item_id() == look.get_itemid()) {
                    fallback = data.get_level() ? data.get_level() : 1;
                    have_fallback = true;
                }
            }

            return fallback;
        }

        // Pet commands and the pet chat prefix are typed into the same bar as ordinary speech, so
        // they are recognized here before the line is sent as general chat.
        bool try_pet_input(const std::string &text) {
            const std::string line = trim_space(text);

            if (line.empty()) {
                return false;
            }

            std::array<PetLook, 3> &pets = Stage::get().get_player().get_pets();
            bool has_pet = false;

            for (const PetLook &look : pets) {
                if (look.get_itemid() && look.get_uniqueid()) {
                    has_pet = true;
                    break;
                }
            }

            if (!has_pet) {
                return false;
            }

            static constexpr const char *PET_PREFIXES[] = { "/pet", "@pet" };

            for (const char *prefix : PET_PREFIXES) {
                const size_t len = std::char_traits<char>::length(prefix);

                if (line.size() < len
                    || !ascii_iequals(line.substr(0, len), prefix)) {
                    continue;
                }

                if (line.size() > len && line[len] != ' '
                    && line[len] != '\t') {
                    continue;
                }

                const std::string message = trim_space(line.substr(len));

                if (message.empty()) {
                    NativeChat::send_line(UIStrings::Chat::PET_USAGE,
                                          NativeChat::LineType::RED,
                                          NativeChat::GENERAL);
                    return true;
                }

                PetLook *lead = nullptr;

                for (PetLook &look : pets) {
                    if (look.get_itemid() && look.get_uniqueid()) {
                        lead = &look;
                        break;
                    }
                }

                if (!lead) {
                    return false;
                }

                if (message.size() > 127) {
                    NativeChat::send_line(UIStrings::Chat::PET_MESSAGE_TOO_LONG,
                                          NativeChat::LineType::RED,
                                          NativeChat::GENERAL);
                    return true;
                }

                PetChatPacket(lead->get_uniqueid(), 0, message).dispatch();
                return true;
            }

            const Inventory &inventory =
                Stage::get().get_player().get_inventory();
            bool handled = false;

            for (PetLook &look : pets) {
                const int32_t item_id = look.get_itemid();

                if (!item_id || !look.get_uniqueid()) {
                    continue;
                }

                const std::string pet_key = std::to_string(item_id);
                img::node interact =
                    img::wz::item["Pet"][pet_key + ".img"]["interact"];

                if (!interact) {
                    continue;
                }

                img::node dialog = img::wz::string["PetDialog.img"][pet_key];
                const uint8_t level = pet_level_for(inventory, look);

                for (img::node entry : interact) {
                    const std::string indexstr = entry.name();

                    if (indexstr.empty()
                        || indexstr.find_first_not_of("0123456789")
                               != std::string::npos) {
                        continue;
                    }

                    const std::string command =
                        entry["command"].get_string();

                    if (command.empty()) {
                        continue;
                    }

                    img::node l0node = entry["l0"];
                    img::node l1node = entry["l1"];
                    const int32_t l0 = l0node
                        ? static_cast<int32_t>(l0node.get_integer())
                        : 1;
                    const int32_t l1 = l1node
                        ? static_cast<int32_t>(l1node.get_integer())
                        : 255;

                    if (level < l0 || level > l1) {
                        continue;
                    }

                    const std::string aliases = dialog[command].get_string();

                    if (aliases.empty() || !alias_matches(line, aliases)) {
                        continue;
                    }

                    int32_t index = 0;

                    for (char c : indexstr) {
                        index = index * 10 + (c - '0');
                    }

                    if (index > 255) {
                        break;
                    }

                    PetCommandPacket(look.get_uniqueid(),
                                     static_cast<uint8_t>(index)).dispatch();
                    handled = true;
                    break;
                }
            }

            return handled;
        }

        // Lines typed into the window, taken in the order they were typed and put on the wire from
        // here - which is the thread that owns the connection, not the one that answered the
        // keyboard.
        void send_typed() {
            JNIEnv *env = current_env();

            if (!env) {
                return;
            }

            auto waiting = static_cast<int32_t>(
                    env->CallStaticIntMethod(g_class, g_pending));
            jintArray target_array = env->NewIntArray(1);

            if (env->ExceptionCheck() || !target_array) {
                env->ExceptionClear();
                return;
            }

            for (int32_t i = 0; i < waiting; i++) {
                jint target = NativeChat::GENERAL;
                auto line = static_cast<jstring>(
                        env->CallStaticObjectMethod(g_class, g_take, target_array));

                if (env->ExceptionCheck() || !line) {
                    env->ExceptionClear();
                    break;
                }

                env->GetIntArrayRegion(target_array, 0, 1, &target);
                const char *text = env->GetStringUTFChars(line, nullptr);

                if (text) {
                    if (*text) {
                        const auto category = static_cast<NativeChat::Category>(target);

                        if (const char *message = rejection(category)) {
                            NativeChat::send_line(message,
                                                 NativeChat::LineType::RED,
                                                 category);
                        } else {
                            switch (category) {
                                case NativeChat::PARTY:
                                case NativeChat::FRIEND:
                                case NativeChat::GUILD:
                                case NativeChat::ALLIANCE: {
                                    const int8_t mode =
                                            category == NativeChat::PARTY ? 1
                                            : category == NativeChat::FRIEND ? 0
                                            : category == NativeChat::GUILD ? 2
                                                                            : 3;
                                    const std::vector<int32_t> recipients =
                                            category == NativeChat::FRIEND
                                            ? g_online_members[NativeChat::FRIEND]
                                            : std::vector<int32_t>();
                                    MultiChatPacket(mode, recipients, text).dispatch();
                                    const std::string sender_name =
                                            Stage::get().get_player().get_name();
                                    const std::string line = sender_name + ": " + text;
                                    NativeChat::send_line(line,
                                            chat_color(category),
                                            category);
                                    if (category == NativeChat::PARTY) {
                                        Stage::get().get_player().speak(line, true);
                                    }
                                    break;
                                }
                                case NativeChat::SPOUSE:
                                    SpouseChatPacket("", text).dispatch();
                                    break;
                                default:
                                    if (!try_pet_input(text)) {
                                        GeneralChatPacket(text, true).dispatch();
                                    }
                                    break;
                            }
                        }
                    }

                    env->ReleaseStringUTFChars(line, text);
                }

                env->DeleteLocalRef(line);
            }

            env->DeleteLocalRef(target_array);
        }

        // The window's buttons are android's and so are the threads that answer them, while the
        // sounds are the game's. A press leaves a mark over there and the click is played from here,
        // on the thread every other sound is played on.
        void play_click() {
            JNIEnv *env = current_env();

            if (!env) {
                return;
            }

            jboolean pressed = env->CallStaticBooleanMethod(g_class, g_take_click);

            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                return;
            }

            if (pressed) {
                Sound(Sound::Name::BUTTON_CLICK).play();
            }
        }

        // Hands the window's standing to the window, once per change. Every trigger for it is a thing
        // the reader does while playing - a controller speaking, a press the interface took - and a
        // controller held down keeps saying so, so the state is kept here rather than asked for again.
        void apply_floating(bool floating) {
            if (g_floating == floating) {
                return;
            }

            g_floating = floating;

            // Nothing to fade until there is a window to fade, and the window that comes next starts
            // out on top of the interface by itself.
            if (!g_shown) {
                return;
            }

            JNIEnv *env = current_env();

            if (!env) {
                return;
            }

            env->CallStaticVoidMethod(g_class, g_set_floating,
                                      floating ? JNI_TRUE : JNI_FALSE);

            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            }
        }

        // Tells the window to come or go, once per change rather than once per frame: the fade itself
        // is android's to run, and asking it again every tick would only restart it.
        void apply_faded(bool faded) {
            if (g_faded == faded) {
                return;
            }

            g_faded = faded;

            if (!g_shown) {
                return;
            }

            JNIEnv *env = current_env();

            if (!env) {
                return;
            }

            env->CallStaticVoidMethod(g_class, g_set_faded, faded ? JNI_TRUE : JNI_FALSE);

            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            }
        }
    }  // namespace

    bool NativeChat::prepare() {
        if (g_ready) {
            return true;
        }

        GLFMDisplay *display = Window::get().get_display();

        if (!display) {
            return false;
        }

        auto *activity = static_cast<ANativeActivity *>(glfmGetAndroidActivity(display));

        g_ready = resolve(activity);
        return g_ready;
    }

    void NativeChat::select_character(int32_t cid) {
        g_character_id = cid;
        g_character_bound = false;

        if (!g_class || !g_select_character) {
            return;
        }

        GLFMDisplay *display = Window::get().get_display();

        if (!display) {
            return;
        }

        auto *activity = static_cast<ANativeActivity *>(glfmGetAndroidActivity(display));
        JNIEnv *env = current_env();

        if (!activity || !env) {
            return;
        }

        env->CallStaticVoidMethod(g_class, g_select_character, activity->clazz,
                                  static_cast<jint>(cid));

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return;
        }

        g_character_bound = true;
    }

    void NativeChat::activate() {
        g_wanted = true;
        g_character_id = Stage::get().get_player().get_cid();
        g_character_bound = false;

        if (prepare()) {
            // Bound before the welcome line is posted: both reach the window in order, so the
            // character's saved lines are restored first and the welcome lands at their end.
            select_character(g_character_id);
            send_line(UIStrings::Chat::WELCOME, YELLOW, NOTICE);
        }
    }

    void NativeChat::deactivate() {
        g_wanted = false;
        g_character_id = 0;
        g_character_bound = false;

        for (auto &members : g_online_members) {
            members.clear();
        }

        g_spouse_id = 0;
        g_spouse_online = false;
        g_obscured = false;
        close();
    }

    void NativeChat::update() {
        for (auto iter : g_cooldowns) {
            iter.second -= Constants::TIMESTEP;
        }

        if (!g_wanted || !available()) {
            return;
        }

        if (Window::get().is_loading()) {
            if (g_shown) {
                apply_faded(false);
            }
            return;
        }

        // The window is not part of the picture the transition fades, so it waits for that to hand
        // the scene back: appearing over a loading screen, or over a map that is still being put
        // together, reads as a window that arrived before the game did.
        if (!g_shown) {
            if (Window::get().is_faded_in()) {
                open();
            }
        }
        else {
            // The window is not part of the picture the transition fades, so it is told to go out with
            // it and come back with it: left to itself it would sit at full strength over a black
            // loading screen, which is the one thing about it that never belonged to the scene.
            if (g_obscured) {
                apply_faded(false);
            }
            else if (Window::get().is_fading_out()) {
                apply_faded(false);
            }
            else if (Window::get().is_fading_in() || Window::get().is_faded_in()) {
                apply_faded(true);
            }

            send_typed();
            play_click();
        }
    }

    bool NativeChat::open() {
        if (g_shown) {
            return true;
        }

        if (!prepare()) {
            return false;
        }

        GLFMDisplay *display = Window::get().get_display();
        int surface_width = 0;
        int surface_height = 0;
        glfmGetDisplaySize(display, &surface_width, &surface_height);

        if (surface_width <= 0 || surface_height <= 0) {
            return false;
        }

        // Interface units are what every window in the game is measured in. The frame they reach
        // is the letterboxed view box, not the whole surface: the scale and the centring offsets
        // come from the same projection the interface is drawn with, or a surface wider than the
        // view's aspect would size and place this window (and its hit test) off by the bar.
        // Window::get_scale() is surface pixels per view unit; interface units are UI_SCALE
        // smaller than view units, so one interface unit is this many surface pixels.
        const float px_per_unit =
                static_cast<float>(Window::get().get_scale() * Constants::UI_SCALE);
        const int32_t origin_x = Window::get().get_offset_x();
        const int32_t origin_y = Window::get().get_offset_y();

        const int16_t view_height = Constants::Constants::get().get_ui_viewheight();
        const int16_t window_height = Constants::NATIVE_CHAT_CHROME
                                      + Constants::NATIVE_CHAT_ROWS * Constants::NATIVE_CHAT_ROW_HEIGHT;

        // Anchored low and left, where the chat bar's scrollback used to be.
        int32_t x = origin_x + to_pixels(Constants::NATIVE_CHAT_MARGIN_X, px_per_unit);
        int32_t y = origin_y
                    + to_pixels(view_height - window_height - Constants::NATIVE_CHAT_MARGIN_Y,
                                px_per_unit);
        int32_t width = to_pixels(Constants::NATIVE_CHAT_WIDTH, px_per_unit);
        int32_t rows = to_pixels(Constants::NATIVE_CHAT_ROWS * Constants::NATIVE_CHAT_ROW_HEIGHT,
                                 px_per_unit);

        if (y < 0) {
            y = 0;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        auto *activity = static_cast<ANativeActivity *>(glfmGetAndroidActivity(display));

        // The window that comes into the world comes into it on top of the interface, and the window
        // says so for itself as it is built; this is kept in step with it so that the first press the
        // interface takes afterwards is taken as the change it is. The window also comes in at nothing
        // and is asked to fade up by itself, so the game's side of that starts at full strength.
        g_floating = true;
        g_faded = true;

        // The window is a window of its own, so Android composites it above the game's surface
        // rather than under it, and it is the game's own frame that says how far it may be dragged.
        // A character bound while the window class was not yet resolved is told now, and the load
        // it posts is queued ahead of the build below so the history is already there to draw.
        if (!g_character_bound) {
            select_character(g_character_id);
        }

        env->CallStaticVoidMethod(g_class, g_show, activity->clazz, px_per_unit,
                                  x, y, width, rows, Constants::NATIVE_CHAT_MAX_LINES,
                                  surface_width, surface_height, origin_x, origin_y);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }

        g_shown = true;
        return true;
    }

    void NativeChat::close() {
        if (!g_shown) {
            return;
        }

        g_shown = false;

        JNIEnv *env = current_env();

        if (!env) {
            return;
        }

        env->CallStaticVoidMethod(g_class, g_hide);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }

    bool NativeChat::available() {
        return g_ready && g_class && g_append;
    }

    void NativeChat::set_online_members(Category category,
                                        const std::vector<int32_t> &ids) {
        if (category < GENERAL || category >= NUM_CATEGORIES) {
            return;
        }

        g_online_members[category] = ids;
    }

    void NativeChat::set_member_online(Category category,
                                       int32_t id,
                                       bool online) {
        if (category < GENERAL || category >= NUM_CATEGORIES || id <= 0) {
            return;
        }

        auto &members = g_online_members[category];
        auto found = std::find(members.begin(), members.end(), id);

        if (online) {
            if (found == members.end()) {
                members.push_back(id);
            }
        } else if (found != members.end()) {
            members.erase(found);
        }

        if (id == g_spouse_id && !online) {
            g_spouse_online = false;
        }
    }

    void NativeChat::set_spouse_id(int32_t id) {
        if (g_spouse_id != id) {
            g_spouse_id = id;
            g_spouse_online = false;
        }
    }

    void NativeChat::set_spouse(int32_t id, bool online) {
        g_spouse_id = id;
        g_spouse_online = id > 0 && online;
    }

    void NativeChat::set_spouse_online(bool online) {
        if (g_spouse_id > 0) {
            g_spouse_online = online;
        }
    }

    void NativeChat::set_obscured(bool obscured) {
        if (g_obscured == obscured) {
            return;
        }

        g_obscured = obscured;
        apply_faded(!obscured);
    }

    bool NativeChat::focus_action(KeyAction::Id action) {
        switch (action) {
            case KeyAction::Id::SAY: focus(GENERAL); return true;
            case KeyAction::Id::PARTY_CHAT: focus(PARTY); return true;
            case KeyAction::Id::FRIENDS_CHAT: focus(FRIEND); return true;
            case KeyAction::Id::GUILD_CHAT: focus(GUILD); return true;
            case KeyAction::Id::ALLIANCE_CHAT: focus(ALLIANCE); return true;
            case KeyAction::Id::TO_SPOUSE: focus(SPOUSE); return true;
            default: return false;
        }
    }

    void NativeChat::toggle_minimized() {
        if (!prepare()) {
            return;
        }

        // A key or button of the game's own interface asking for the window is the reader asking
        // for it: it comes up on top of the interface and takes touches at once. Left sunk under
        // the interface, the form the toggle brings up would let the next press fall through to
        // the game - it could not even be dragged until it was raised by a tap on it afterwards.
        apply_floating(true);

        JNIEnv *env = current_env();

        if (!env || !g_toggle_minimized) {
            return;
        }

        env->CallStaticVoidMethod(g_class, g_toggle_minimized);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }

    void NativeChat::focus(Category category) {
        if (category < GENERAL || category >= NUM_CATEGORIES || !prepare()) {
            return;
        }

        if (!g_shown && !open()) {
            return;
        }

        set_obscured(false);

        JNIEnv *env = current_env();

        if (!env || !g_focus) {
            return;
        }

        env->CallStaticVoidMethod(g_class, g_focus, static_cast<jint>(category));

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }

    void NativeChat::send_line(const std::string &line,
                               LineType type,
                               Category category) {
        post(category, colored(type), line);
    }

    void NativeChat::display_message(Messages::Type line, LineType type) {
        if (g_cooldowns[line] > 0) {
            return;
        }

        std::string message = Messages::messages[line];
        send_line(message, type, BATTLE);

        g_cooldowns[line] = MESSAGE_COOLDOWN_;
    }

    void NativeChat::sink() {
        apply_floating(false);
    }

    void NativeChat::raise() {
        // Not while a direction is still being held. A press that gets through to the game under a
        // window that is out of the way is one the reader makes with the free hand while the other
        // is still on the stick, and a window that comes up in the middle of a run takes the
        // keyboard away from the game and leaves the reader steering nothing.
        if (Gamepad::get().movement_held()) {
            return;
        }

        apply_floating(true);
    }

    bool NativeChat::covers(int16_t x, int16_t y) {
        if (!g_shown || !available() || !g_touched) {
            return false;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        auto hit = env->CallStaticBooleanMethod(g_class, g_touched, static_cast<jint>(x),
                                                static_cast<jint>(y));

        if (env->ExceptionCheck()) {
            env->ExceptionClear();

            return false;
        }

        return hit == JNI_TRUE;
    }

    void NativeChat::post(Category category, Color::Name color, const std::string &line) {
        if (!available() || line.empty()) {
            return;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return;
        }

        jstring text = env->NewStringUTF(line.c_str());

        if (!text) {
            env->ExceptionClear();
            return;
        }

        env->CallStaticVoidMethod(g_class, g_append, static_cast<jint>(category),
                                  static_cast<jint>(packed(color)), text);
        env->DeleteLocalRef(text);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }
}  // namespace ms
