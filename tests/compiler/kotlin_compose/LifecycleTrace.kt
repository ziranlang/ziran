package probe

import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry

// Exercise the AndroidX state machine on the JVM without a platform main looper.
private class TraceOwner : LifecycleOwner {
    override val lifecycle = LifecycleRegistry.createUnsafe(this)
}

fun main() {
    val owner = TraceOwner()
    val registry = owner.lifecycle
    val state = registry.currentStateFlow
    val trace = mutableListOf<String>()
    var starts = 0
    var stops = 0
    registry.addObserver(LifecycleEventObserver { _, event ->
        if (event == Lifecycle.Event.ON_START) starts++
        if (event == Lifecycle.Event.ON_STOP) stops++
        trace.add(event.name)
    })
    for (event in listOf(
        Lifecycle.Event.ON_CREATE, Lifecycle.Event.ON_START, Lifecycle.Event.ON_RESUME,
        Lifecycle.Event.ON_PAUSE, Lifecycle.Event.ON_RESUME, Lifecycle.Event.ON_PAUSE,
        Lifecycle.Event.ON_STOP, Lifecycle.Event.ON_START, Lifecycle.Event.ON_STOP,
        Lifecycle.Event.ON_DESTROY,
    )) {
        registry.handleLifecycleEvent(event)
        check(state.value == event.targetState)
        check(starts - stops == if (state.value.isAtLeast(Lifecycle.State.STARTED)) 1 else 0)
        println("${event.name} ${state.value}")
    }
    check(starts == 2 && stops == 2 && trace.size == 10)
    check(registry.observerCount == 0)
}
