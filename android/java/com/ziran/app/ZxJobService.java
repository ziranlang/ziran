package com.ziran.app;

import android.app.Service;
import android.app.job.JobParameters;
import android.app.job.JobService;
import java.util.HashMap;
import java.util.Map;
import org.json.JSONException;
import org.json.JSONObject;

/** Runs scheduled jobs in the process image. Android owns the binding and wake lock. */
public abstract class ZxJobService extends JobService {
    // Every callback and finish request runs on the main looper.
    private static long lastToken;
    private final HashMap<String, JobParameters> running = new HashMap<>();

    /** False when Android would ignore the call: the job already ended. */
    public static boolean finish(String component, String token, boolean reschedule) {
        return CheckedRuntime.uiCall(() -> {
            Service service = ServiceLifecycle.find(component);
            if (!(service instanceof ZxJobService))
                return false;
            JobParameters job = ((ZxJobService) service).running.remove(token);
            if (job == null)
                return false;
            ((ZxJobService) service).jobFinished(job, reschedule);
            return true;
        });
    }

    private boolean dispatch(String op, String token, JobParameters job) {
        JSONObject wire;
        try {
            wire = new JSONObject().put("token", token).put("jobId", job.getJobId());
        } catch (JSONException error) {
            throw new IllegalArgumentException("Invalid Android job", error);
        }
        String reply = ServiceLifecycle.dispatch(this, op, null, 0, 0, wire);
        if (!"true".equals(reply) && !"false".equals(reply))
            throw new IllegalStateException("Invalid ZX job reply: " + reply);
        return "true".equals(reply);
    }

    @Override
    public final void onCreate() {
        super.onCreate();
        ServiceLifecycle.create(this);
    }

    @Override
    public final boolean onStartJob(JobParameters job) {
        String token = Long.toString(++lastToken);
        // The handler may finish the job before this callback returns.
        running.put(token, job);
        boolean working = false;
        try {
            working = dispatch("startJob", token, job);
        } finally {
            if (!working)
                running.remove(token);
        }
        CheckedRuntime.scheduleStartedFrame(true);
        return working;
    }

    @Override
    public final boolean onStopJob(JobParameters job) {
        // Android delivers a new JobParameters object for the same running job.
        String token = null;
        for (Map.Entry<String, JobParameters> entry : running.entrySet()) {
            if (entry.getValue().getJobId() == job.getJobId())
                token = entry.getKey();
        }
        // A finish request can cross Android's stop request.
        if (token == null)
            token = Long.toString(++lastToken);
        try {
            return dispatch("stopJob", token, job);
        } finally {
            running.remove(token);
            CheckedRuntime.scheduleStartedFrame(true);
        }
    }

    @Override
    public final void onDestroy() {
        running.clear();
        try {
            ServiceLifecycle.destroy(this);
        } finally {
            super.onDestroy();
        }
    }
}
