package com.ziran.app;

import android.app.Activity;
import android.content.Intent;

/** One-shot platform results shared by optional Java service providers. */
public abstract class ResultActivity extends Activity implements ResultHost {
    private final Results results = new Results();
    public int registerResult(Result result) {
        return results.register(result);
    }
    public void removeResult(int id) {
        results.remove(id);
    }
    @Override
    protected void onDestroy() {
        results.cancelAll(RESULT_CANCELED);
        super.onDestroy();
    }
    @Override
    protected void onActivityResult(int request, int code, Intent data) {
        if (!results.deliver(request, code, data))
            super.onActivityResult(request, code, data);
    }
}
