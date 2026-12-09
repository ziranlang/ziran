package com.ziran.app;

import android.app.Activity;
import android.content.Intent;
import android.util.SparseArray;

/** One-shot platform results shared by optional Java service providers. */
public abstract class ResultActivity extends Activity {
    public interface Result {
        void receive(int code, Intent data);
    }
    private final SparseArray<Result> results = new SparseArray<>();
    private int nextResult;
    public int registerResult(Result result) {
        if (nextResult == 65535)
            throw new IllegalStateException("Activity result capacity exhausted");
        int id = ++nextResult;
        results.put(id, result);
        return id;
    }
    public void removeResult(int id) {
        results.remove(id);
    }
    @Override
    protected void onDestroy() {
        while (results.size() != 0) {
            Result result = results.valueAt(0);
            results.removeAt(0);
            result.receive(RESULT_CANCELED, null);
        }
        super.onDestroy();
    }
    @Override
    protected void onActivityResult(int request, int code, Intent data) {
        Result result = results.get(request);
        if (result == null) {
            super.onActivityResult(request, code, data);
            return;
        }
        results.remove(request);
        result.receive(code, data);
    }
}
