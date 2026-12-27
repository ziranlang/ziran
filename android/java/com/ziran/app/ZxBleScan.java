package com.ziran.app;

import android.Manifest;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothManager;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanRecord;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.ParcelUuid;
import java.util.ArrayList;
import java.util.List;
import java.util.Objects;
import java.util.UUID;

/**
 * One main-thread scan. The host owns permission prompts, adapter settings and
 * timeout.
 */
public final class ZxBleScan implements AutoCloseable {
    public static final int PERMISSION_DENIED = -1;
    public static final int UNAVAILABLE = -2;
    public static final int START_FAILED = -3;

    public interface Callback {
        /** Either name may be null. */
        void onResult(String address, String advertisedName, String deviceName);
        /** Android scan error or a negative bridge error. Ends this scan. */
        void onFailure(int code);
    }

    interface Scanner {
        void start(UUID[] services, Session session);
    }

    private final Scanner scanner;
    private Session active;
    private boolean closed;

    public ZxBleScan(Context context) {
        Context app = context.getApplicationContext();
        scanner = (services, session) -> startAndroid(app, services, session);
    }

    ZxBleScan(Scanner scanner) {
        this.scanner = scanner;
    }

    final class Session implements Callback {
        private Callback callback;
        Runnable cancel;

        Session(Callback callback) {
            this.callback = callback;
        }

        boolean current() {
            return active == this;
        }

        @Override
        public void onResult(String address, String advertisedName, String deviceName) {
            if (current()) {
                callback.onResult(address, advertisedName, deviceName);
            }
        }

        @Override
        public void onFailure(int code) {
            if (current()) {
                Callback target = callback;
                stop();
                target.onFailure(code);
            }
        }
    }

    /** Replace the previous scan. A result must match at least one service UUID. */
    public void start(UUID[] services, Callback callback) {
        if (closed) {
            throw new IllegalStateException("Scanner closed");
        }
        Objects.requireNonNull(callback);
        if (services.length == 0) {
            throw new IllegalArgumentException("Missing service UUID");
        }
        for (UUID service : services) {
            Objects.requireNonNull(service);
        }
        stop();
        Session session = new Session(callback);
        active = session;
        try {
            scanner.start(services, session);
        } catch (RuntimeException error) {
            if (!session.current()) {
                throw error;
            }
            session.onFailure(
                error instanceof SecurityException ? PERMISSION_DENIED : START_FAILED);
        }
    }

    public void stop() {
        Session session = active;
        if (session == null) {
            return;
        }
        active = null;
        session.callback = null;
        Runnable cancel = session.cancel;
        session.cancel = null;
        if (cancel != null) {
            try {
                cancel.run();
            } catch (SecurityException | IllegalStateException ignored) {
                // Permission revoked or Bluetooth switched off during discovery.
            }
        }
    }

    @Override
    public void close() {
        closed = true;
        stop();
    }

    private static boolean granted(Context app, String permission) {
        return app.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED;
    }

    private static void startAndroid(Context app, UUID[] services, Session session) {
        boolean allowed = Build.VERSION.SDK_INT >= 31
            ? granted(app, Manifest.permission.BLUETOOTH_SCAN)
                && granted(app, Manifest.permission.BLUETOOTH_CONNECT)
            : granted(app, Manifest.permission.ACCESS_FINE_LOCATION)
                && granted(app, Manifest.permission.BLUETOOTH)
                && granted(app, Manifest.permission.BLUETOOTH_ADMIN);
        if (!allowed) {
            session.onFailure(PERMISSION_DENIED);
            return;
        }
        BluetoothManager manager = app.getSystemService(BluetoothManager.class);
        BluetoothAdapter adapter = manager == null ? null : manager.getAdapter();
        BluetoothLeScanner scanner =
            adapter == null ? null : adapter.getBluetoothLeScanner();
        if (scanner == null) {
            session.onFailure(UNAVAILABLE);
            return;
        }
        List<ScanFilter> filters = new ArrayList<>();
        for (UUID service : services) {
            filters.add(new ScanFilter.Builder()
                    .setServiceUuid(new ParcelUuid(service))
                    .build());
        }
        ScanSettings settings = new ScanSettings.Builder()
                                    .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
                                    .build();
        ScanCallback listener = new ScanCallback() {
            @Override
            public void onScanResult(int type, ScanResult result) {
                if (!session.current()) {
                    return;
                }
                BluetoothDevice device = result.getDevice();
                ScanRecord record = result.getScanRecord();
                String address;
                String name;
                try {
                    address = device.getAddress();
                    name = device.getName();
                } catch (SecurityException denied) {
                    session.onFailure(PERMISSION_DENIED);
                    return;
                }
                session.onResult(
                    address, record == null ? null : record.getDeviceName(), name);
            }

            @Override
            public void onBatchScanResults(List<ScanResult> results) {
                for (ScanResult result : results) {
                    onScanResult(ScanSettings.CALLBACK_TYPE_ALL_MATCHES, result);
                }
            }

            @Override
            public void onScanFailed(int code) {
                session.onFailure(code);
            }
        };
        session.cancel = () -> scanner.stopScan(listener);
        scanner.startScan(filters, settings, listener);
    }
}
