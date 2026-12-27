package xyz.waozi.sleep

import java.net.URI
import java.net.URISyntaxException

private fun accepts(target: String): Boolean {
    return try {
        val uri = URI(target).parseServerAuthority()
        uri.scheme.equals("https", ignoreCase = true) && !uri.host.isNullOrBlank() &&
            uri.rawUserInfo == null && uri.rawFragment == null && !uri.rawAuthority.endsWith(':') &&
            (uri.port == -1 || uri.port in 1..65535)
    } catch (_: URISyntaxException) { false }
}

fun main() {
    println(accepts("HTTPS://example.org:443/path"))
    println(accepts("https://example.org:"))
    println(accepts("https://bad host"))
    println(accepts("https://example.org/#part"))
    println(accepts("https://bad_host"))
    println(accepts("https://example.org/%GG"))
    println(accepts("https://a@example.org"))
    println(accepts("relative"))
    val link = java.net.URI("https://u%20v@example.org:8080/a%20b#x%2Fy")
    println(link.userInfo)
    println(link.fragment)
    println(link.port)
    println(runCatching { URI("%invalid").port }.getOrDefault(8))
    println(runCatching { URI("https://example.org").port }.getOrDefault(8))
    println(runCatching { URI("relative").host }.getOrDefault("missing"))
    var calls = 0
    fun next(): Int { calls++; return calls }
    val result = runCatching { next() }
    println(result.getOrNull())
    println(result.isSuccess)
    val failure = runCatching { URI("%invalid").port }
    println(failure.getOrNull())
    println(failure.isFailure)
    println(result.getOrDefault(next()))
    println(calls)
    println(result.getOrElse { next() })
    println(calls)
    println(failure.getOrElse { if (it === failure.exceptionOrNull()) next() else -1 })
    println(calls)
    println(runCatching { URI("relative").host }.getOrElse { "missing" })
    println(runCatching { URI("%invalid").host }.getOrElse { "Invalid host" })
    println(runCatching { failure.getOrElse { error("callback") } }.isFailure)
}
