package com.ziran.app;

import android.content.Intent;
import android.util.SparseArray;

/** An activity that delivers one-shot platform results to Java service providers. */
public interface ResultHost {
    interface Result {
        void receive(int code, Intent data);
    }

    int registerResult(Result result);

    void removeResult(int id);

    /** The pending results of one activity. */
    final class Results {
        private final SparseArray<Result> results = new SparseArray<>();
        private int nextResult;

        public int register(Result result) {
            if (nextResult == 65535)
                throw new IllegalStateException("Activity result capacity exhausted");
            int id = ++nextResult;
            results.put(id, result);
            return id;
        }

        public void remove(int id) {
            results.remove(id);
        }

        /** Returns false when no provider registered the request. */
        public boolean deliver(int request, int code, Intent data) {
            Result result = results.get(request);
            if (result == null)
                return false;
            results.remove(request);
            result.receive(code, data);
            return true;
        }

        public void cancelAll(int canceled) {
            while (results.size() != 0) {
                Result result = results.valueAt(0);
                results.removeAt(0);
                result.receive(canceled, null);
            }
        }
    }
}
