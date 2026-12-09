#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
ZIRAN_ANDROID_BUILD=apps/waozi/practice/build/android \
ZIRAN_ANDROID_MANIFEST=apps/waozi/practice/android/manifest.xml \
ZIRAN_ANDROID_PACKAGE=xyz.waozi.practice \
ZIRAN_ANDROID_APK=apps/waozi/practice/build/practice.apk \
    android/build.sh "${1:-build}" apps/waozi/practice/app.tsx
