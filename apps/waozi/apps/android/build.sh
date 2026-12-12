#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
app=apps/waozi/apps
ZIRAN_ANDROID_MANIFEST="$app/android/manifest.xml" \
ZIRAN_ANDROID_PACKAGE=xyz.waozi.apps \
ZIRAN_ANDROID_APK="$app/build/apps.apk" \
    android/build.sh "${1:-build}" "$app/app.tsx"
