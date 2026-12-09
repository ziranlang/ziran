package com.ziran.app;

import android.content.ComponentName;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.pm.PackageManager;
import android.content.pm.ProviderInfo;
import android.database.Cursor;
import android.net.Uri;
import android.os.Binder;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.FutureTask;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;
import java.util.regex.Pattern;

/** Dispatches a signed caller's request into the installed app's active ZX runtime. */
public final class InstalledServiceProvider extends ContentProvider {
    private static final String PREFIX = "org.ziranlang.installedapp.";
    private static final String METHOD = PREFIX + "request";
    private static final String API = "org.ziranlang.installed-api";
    private static final int LIMIT = 1024 * 1024;
    private static final Pattern APP_ID = Pattern.compile("[a-z][a-z0-9-]{0,62}");
    private final Handler dispatcher = new Handler(Looper.getMainLooper());
    private String id;
    private int api;

    @Override
    public void attachInfo(Context context, ProviderInfo info) {
        String authority = info.authority;
        if (authority != null && authority.startsWith(PREFIX)) {
            String declared = authority.substring(PREFIX.length());
            if (APP_ID.matcher(declared).matches() && !declared.equals("apps")) {
                try {
                    ProviderInfo installed =
                        context.getPackageManager().getProviderInfo(
                            new ComponentName(info.packageName, info.name),
                            PackageManager.GET_META_DATA);
                    if (installed.metaData != null
                        && installed.metaData.get(API) instanceof Integer) {
                        id = declared;
                        api = installed.metaData.getInt(API);
                    }
                } catch (PackageManager.NameNotFoundException uninstalled) {
                    // A provider with no current installation cannot serve requests.
                }
            }
        }
        super.attachInfo(context, info);
    }

    @Override
    public boolean onCreate() {
        return id != null && api > 0;
    }

    @Override
    public Bundle call(String method, String request, Bundle extras) {
        if (id == null || api <= 0 || !METHOD.equals(method) || !fits(request)
            || extras == null || !id.equals(extras.getString("id"))
            || !(extras.get("api") instanceof Integer) || extras.getInt("api") != api) {
            return null;
        }
        Context context = getContext();
        // ContentProvider.call does not enforce read or write permissions.
        if (context == null
            || (!request.equals("api")
                && context.getPackageManager().checkSignatures(
                       Binder.getCallingUid(), Process.myUid())
                    != PackageManager.SIGNATURE_MATCH)) {
            return null;
        }
        String reply;
        if (Looper.myLooper() == Looper.getMainLooper()) {
            reply = ZxActivity.dispatchInstalledService(id, request);
        } else {
            FutureTask<String> task = new FutureTask<>(
                () -> ZxActivity.dispatchInstalledService(id, request));
            if (!dispatcher.post(task)) {
                return null;
            }
            try {
                reply = task.get(2, TimeUnit.SECONDS);
            } catch (InterruptedException interrupted) {
                dispatcher.removeCallbacks(task);
                task.cancel(false);
                Thread.currentThread().interrupt();
                return null;
            } catch (ExecutionException | TimeoutException unavailable) {
                dispatcher.removeCallbacks(task);
                task.cancel(false);
                return null;
            }
        }
        if (!fits(reply)) {
            return null;
        }
        Bundle answer = new Bundle();
        answer.putString("reply", reply);
        return answer;
    }

    private static boolean fits(String text) {
        return text != null && text.length() <= LIMIT
            && text.getBytes(StandardCharsets.UTF_8).length <= LIMIT;
    }

    @Override
    public Cursor query(
        Uri uri, String[] projection, String selection, String[] args, String order) {
        return null;
    }

    @Override
    public String getType(Uri uri) {
        return null;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] args) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] args) {
        return 0;
    }
}
