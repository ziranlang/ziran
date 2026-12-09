#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
ZIRAN_ANDROID_BUILD=apps/waozi/diary/build/android \
ZIRAN_ANDROID_MANIFEST=apps/waozi/diary/android/AndroidManifest.xml \
ZIRAN_ANDROID_PACKAGE=xyz.waozi.diary \
ZIRAN_ANDROID_APK=apps/waozi/diary/build/diary.apk \
    android/build.sh "${1:-build}" apps/waozi/diary/app.tsx
