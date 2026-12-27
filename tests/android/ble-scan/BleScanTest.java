package com.ziran.app;

import java.util.UUID;

public final class BleScanTest implements ZxBleScan.Scanner, ZxBleScan.Callback {
    private final UUID[] filters = {new UUID(0, 1), new UUID(0, 2)};
    private final ZxBleScan scan = new ZxBleScan(this);
    private ZxBleScan.Session last;
    private int stops;
    private int results;
    private int failures;
    private int failure;
    private RuntimeException startError;

    @Override
    public void start(UUID[] services, ZxBleScan.Session session) {
        assert java.util.Arrays.equals(services, filters);
        last = session;
        session.cancel = () -> {
            stops++;
            session.onFailure(99);
            session.onResult("stale", null, null);
            if (startError instanceof SecurityException) {
                throw new SecurityException();
            }
        };
        if (startError != null) {
            throw startError;
        }
    }

    @Override
    public void onResult(String address, String advertised, String device) {
        assert address.equals("address");
        if (results == 0) {
            assert advertised == null && "device".equals(device);
        } else {
            assert "advertised".equals(advertised) && device == null;
        }
        results++;
    }

    @Override
    public void onFailure(int code) {
        assert !last.current();
        failures++;
        failure = code;
    }

    private void run() {
        try {
            scan.start(new UUID[0], this);
            throw new AssertionError("unfiltered scan");
        } catch (IllegalArgumentException expected) {
            assert last == null;
        }
        scan.start(filters, this);
        ZxBleScan.Session first = last;
        first.onResult("address", null, "device");
        scan.start(filters, this);
        first.onResult("stale", null, null);
        first.onFailure(1);
        last.onResult("address", "advertised", null);
        assert stops == 1 && results == 2 && failures == 0;
        last.onFailure(6);
        last.onFailure(7);
        scan.stop();
        assert stops == 2 && failure == 6 && failures == 1;
        startError = new SecurityException();
        scan.start(filters, this);
        assert stops == 3 && failure == ZxBleScan.PERMISSION_DENIED;
        startError = new IllegalStateException();
        scan.start(filters, this);
        assert stops == 4 && failure == ZxBleScan.START_FAILED;
        startError = null;
        scan.start(filters, this);
        scan.stop();
        scan.stop();
        last.onResult("stale", null, null);
        scan.start(filters, this);
        scan.close();
        scan.close();
        last.onFailure(5);
        assert stops == 6 && results == 2 && failures == 3;
        try {
            scan.start(filters, this);
            throw new AssertionError("reopened after close");
        } catch (IllegalStateException expected) {
            assert !last.current();
        }
    }

    public static void main(String[] args) {
        new BleScanTest().run();
        System.out.println("PASS BLE scan lifecycle");
    }
}
