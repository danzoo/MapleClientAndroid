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
#include "NativeLogin.h"

#include <jni.h>

#include <android/log.h>

#include <string>

#include "../Constants.h"
#include "Window.h"
#include "glfm.h"

namespace ms {
    namespace {
        JavaVM *g_vm = nullptr;
        jclass g_class = nullptr;
        jmethodID g_show = nullptr;
        jmethodID g_hide = nullptr;
        jmethodID g_pending = nullptr;
        jmethodID g_take = nullptr;
        jmethodID g_active = nullptr;
        jmethodID g_message = nullptr;
        bool g_ready = false;
        bool g_wanted = false;
        bool g_shown = false;

        // The dialog is centred on the point the old input window was drawn about, in interface
        // units. Its size is in the same units so that the form holds its place wherever the login
        // picture is letterboxed.
        constexpr int16_t DIALOG_CENTRE_X = 400;
        constexpr int16_t DIALOG_CENTRE_Y = 321;
        constexpr int16_t DIALOG_WIDTH = 340;
        constexpr int16_t DIALOG_HEIGHT = 210;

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

        // FindClass from a thread the VM did not start cannot see app classes, so the window class
        // is reached through the activity's own loader, the way the other native windows are.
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

            jstring name = env->NewStringUTF("openMapleClient.NativeLogin");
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
            if (g_class && g_show && g_hide && g_pending && g_take
                && g_active && g_message) {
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

            g_show = env->GetStaticMethodID(
                    g_class, "show", "(Ljava/lang/Object;FIIIIII)V");
            g_hide = env->GetStaticMethodID(g_class, "hide", "()V");
            g_pending = env->GetStaticMethodID(g_class, "pending", "()I");
            g_take = env->GetStaticMethodID(g_class, "take", "()[Ljava/lang/String;");
            g_active = env->GetStaticMethodID(g_class, "setActive", "(Z)V");
            g_message = env->GetStaticMethodID(g_class, "setMessage", "(Ljava/lang/String;)V");

            if (env->ExceptionCheck() || !g_show || !g_hide || !g_pending || !g_take
                || !g_active || !g_message) {
                __android_log_print(ANDROID_LOG_ERROR, "NativeLogin",
                                    "JNI method lookup failed; native login disabled");
                env->ExceptionClear();
                env->DeleteGlobalRef(g_class);
                g_class = nullptr;
                g_show = nullptr;
                g_hide = nullptr;
                g_pending = nullptr;
                g_take = nullptr;
                g_active = nullptr;
                g_message = nullptr;
                return false;
            }

            return true;
        }

        int32_t to_pixels(float units, float px_per_unit) {
            return static_cast<int32_t>(units * px_per_unit + 0.5f);
        }
    }  // namespace

    bool NativeLogin::prepare() {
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

    bool NativeLogin::open() {
        if (g_shown || !prepare()) {
            return g_shown;
        }

        GLFMDisplay *display = Window::get().get_display();

        if (!display) {
            return false;
        }

        int32_t surface_width = 0;
        int32_t surface_height = 0;
        glfmGetDisplaySize(display, &surface_width, &surface_height);

        if (surface_width <= 0 || surface_height <= 0) {
            return false;
        }

        const float px_per_unit =
                static_cast<float>(Window::get().get_scale() * Constants::UI_SCALE);
        const int32_t origin_x = Window::get().get_offset_x();
        const int32_t origin_y = Window::get().get_offset_y();
        const int32_t width = to_pixels(DIALOG_WIDTH, px_per_unit);
        const int32_t height = to_pixels(DIALOG_HEIGHT, px_per_unit);
        const int32_t x = origin_x
                          + to_pixels(DIALOG_CENTRE_X - DIALOG_WIDTH / 2, px_per_unit);
        const int32_t y = origin_y
                          + to_pixels(DIALOG_CENTRE_Y - DIALOG_HEIGHT / 2, px_per_unit);

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        auto *activity = static_cast<ANativeActivity *>(glfmGetAndroidActivity(display));
        env->CallStaticVoidMethod(g_class, g_show, activity->clazz, px_per_unit,
                                  x, y, width, height, surface_width, surface_height);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }

        g_shown = true;
        return true;
    }

    void NativeLogin::close() {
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

    void NativeLogin::activate() {
        g_wanted = true;
        prepare();
    }

    void NativeLogin::deactivate() {
        g_wanted = false;
        close();
    }

    void NativeLogin::update() {
        if (g_wanted && !g_shown) {
            open();
        }
    }

    bool NativeLogin::available() {
        return g_ready && g_class && g_show && g_take;
    }

    bool NativeLogin::pending() {
        if (!available()) {
            return false;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        auto waiting = static_cast<int32_t>(env->CallStaticIntMethod(g_class, g_pending));

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }

        return waiting > 0;
    }

    bool NativeLogin::take(std::string &account, std::string &password) {
        if (!available()) {
            return false;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        auto values = static_cast<jobjectArray>(
                env->CallStaticObjectMethod(g_class, g_take));

        if (env->ExceptionCheck() || !values) {
            env->ExceptionClear();
            return false;
        }

        if (env->GetArrayLength(values) < 2) {
            env->DeleteLocalRef(values);
            return false;
        }

        auto account_value = static_cast<jstring>(env->GetObjectArrayElement(values, 0));
        auto password_value = static_cast<jstring>(env->GetObjectArrayElement(values, 1));

        if (account_value) {
            const char *chars = env->GetStringUTFChars(account_value, nullptr);

            if (chars) {
                account = chars;
                env->ReleaseStringUTFChars(account_value, chars);
            }

            env->DeleteLocalRef(account_value);
        }

        if (password_value) {
            const char *chars = env->GetStringUTFChars(password_value, nullptr);

            if (chars) {
                password = chars;
                env->ReleaseStringUTFChars(password_value, chars);
            }

            env->DeleteLocalRef(password_value);
        }

        env->DeleteLocalRef(values);
        return !account.empty() && !password.empty();
    }

    void NativeLogin::set_active(bool active) {
        if (!available()) {
            return;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return;
        }

        env->CallStaticVoidMethod(g_class, g_active, active ? JNI_TRUE : JNI_FALSE);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }

    void NativeLogin::set_message(const std::string &message) {
        if (!available()) {
            return;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return;
        }

        jstring text = env->NewStringUTF(message.c_str());
        env->CallStaticVoidMethod(g_class, g_message, text);
        env->DeleteLocalRef(text);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }
}  // namespace ms
