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
#include "NativeInput.h"

#include <jni.h>

#include <android/log.h>

#include "Window.h"
#include "glfm.h"

namespace ms {
    namespace {
        JavaVM *g_vm = nullptr;
        jclass g_class = nullptr;
        jobject g_activity = nullptr;
        jmethodID g_open = nullptr;
        jmethodID g_close = nullptr;
        jmethodID g_take_text = nullptr;
        jmethodID g_take_enter = nullptr;
        bool g_active = false;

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

        jclass load_helper_class(JNIEnv *env, ANativeActivity *activity) {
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

            jstring name = env->NewStringUTF("openMapleClient.NativeInput");
            auto helper = static_cast<jclass>(
                    env->CallObjectMethod(class_loader, load_class, name));

            env->DeleteLocalRef(name);
            env->DeleteLocalRef(class_loader);

            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                return nullptr;
            }

            return helper;
        }
    }  // namespace

    bool NativeInput::resolve() {
        if (g_class && g_open && g_close && g_take_text && g_take_enter) {
            return true;
        }

        GLFMDisplay *display = Window::get().get_display();

        if (!display) {
            return false;
        }

        auto *activity = static_cast<ANativeActivity *>(glfmGetAndroidActivity(display));

        if (!activity || !activity->vm) {
            return false;
        }

        g_vm = activity->vm;
        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        jclass local = load_helper_class(env, activity);

        if (!local) {
            __android_log_print(ANDROID_LOG_ERROR, "NativeInput", "helper class not found");
            return false;
        }

        g_class = static_cast<jclass>(env->NewGlobalRef(local));
        env->DeleteLocalRef(local);
        g_activity = env->NewGlobalRef(activity->clazz);

        g_open = env->GetStaticMethodID(g_class, "open",
                                        "(Ljava/lang/Object;Ljava/lang/String;II)V");
        g_close = env->GetStaticMethodID(g_class, "close", "()V");
        g_take_text = env->GetStaticMethodID(g_class, "takeText", "()Ljava/lang/String;");
        g_take_enter = env->GetStaticMethodID(g_class, "takeEnter", "()Z");

        if (env->ExceptionCheck() || !g_open || !g_close || !g_take_text || !g_take_enter) {
            __android_log_print(ANDROID_LOG_ERROR, "NativeInput", "JNI method lookup failed");
            env->ExceptionClear();
            env->DeleteGlobalRef(g_class);
            env->DeleteGlobalRef(g_activity);
            g_class = nullptr;
            g_activity = nullptr;
            g_open = nullptr;
            g_close = nullptr;
            g_take_text = nullptr;
            g_take_enter = nullptr;

            return false;
        }

        return true;
    }

    bool NativeInput::open(const std::string &text, size_t limit, size_t byteLimit) {
        if (!resolve()) {
            return false;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        jstring seeded = env->NewStringUTF(text.c_str());

        if (!seeded) {
            env->ExceptionClear();
            return false;
        }

        env->CallStaticVoidMethod(g_class, g_open, g_activity, seeded,
                                  static_cast<jint>(limit),
                                  static_cast<jint>(byteLimit));
        env->DeleteLocalRef(seeded);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }

        g_active = true;
        return true;
    }

    void NativeInput::close() {
        if (!g_active) {
            return;
        }

        g_active = false;

        if (!resolve()) {
            return;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return;
        }

        env->CallStaticVoidMethod(g_class, g_close);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }

    bool NativeInput::active() {
        return g_active;
    }

    bool NativeInput::take_text(std::string &out) {
        if (!g_active || !resolve()) {
            return false;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        auto text = static_cast<jstring>(
                env->CallStaticObjectMethod(g_class, g_take_text));

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }

        if (!text) {
            return false;
        }

        const char *chars = env->GetStringUTFChars(text, nullptr);
        bool copied = false;

        if (chars) {
            out = chars;
            env->ReleaseStringUTFChars(text, chars);
            copied = true;
        }

        env->DeleteLocalRef(text);
        return copied;
    }

    bool NativeInput::take_enter() {
        if (!g_active || !resolve()) {
            return false;
        }

        JNIEnv *env = current_env();

        if (!env) {
            return false;
        }

        jboolean pressed = env->CallStaticBooleanMethod(g_class, g_take_enter);

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }

        return pressed == JNI_TRUE;
    }
}  // namespace ms
