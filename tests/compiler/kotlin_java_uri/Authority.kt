package xyz.waozi.sleep

import java.net.URI
import java.net.URISyntaxException

private fun inspect(target: String) {
    try {
        val uri = URI(target).parseServerAuthority()
        println(uri.scheme)
        println(uri.host)
        println(uri.rawUserInfo)
        println(uri.rawFragment)
        println(uri.rawAuthority)
        println(uri.port)
    } catch (_: URISyntaxException) {
        println("syntax")
    }
    println(try {
        val uri = URI(target).parseServerAuthority()
        uri.scheme.equals("https", ignoreCase = true) && !uri.host.isNullOrBlank() &&
            uri.rawUserInfo == null && uri.rawFragment == null && !uri.rawAuthority.endsWith(':') &&
            (uri.port == -1 || uri.port in 1..65535)
    } catch (_: URISyntaxException) { false })
}

fun main() {
    inspect("HTTPS://Example.org:443/a%20b?q=[ok]")
    inspect("https://u%40v@example.org:00080/#a%2Fb")
    inspect("https://@example.org/#")
    inspect("https://a@b@example.org")
    inspect("https://example.org:")
    inspect("https://example.org:0")
    inspect("https://example.org:65535")
    inspect("https://example.org:65536")
    inspect("https://example.org:2147483647")
    inspect("https://example.org:2147483648")
    inspect("https://example.org:-1")
    inspect("https://example.org:80:90")
    inspect("https://example.org/%")
    inspect("https://example.org/%xx")
    inspect("https://example.org/a[b]")
    inspect("https://example.org/a b")
    inspect("https://example.org/a\u007fb")
    inspect("https://example.org/a\u0085b")
    inspect("https://example.org/#a#b")
    inspect("https://bad_host")
    inspect("https://a.-b")
    inspect("https://a-.b")
    inspect("https://a..b")
    inspect("https://a.1a")
    inspect("https://123")
    inspect("https://123.")
    inspect("https://1.example.")
    inspect("https://1.2")
    inspect("https://127.0.0.1")
    inspect("https://127.0.0.256")
    inspect("https://127.0.0.1.")
    inspect("https://[::]")
    inspect("https://[::1]:443")
    inspect("https://[fe80::1%eth0]:443/a#f")
    inspect("https://[fe80::1%25en_1.2]")
    inspect("https://[fe80::1%]")
    inspect("https://[fe80::1%bad-id]")
    inspect("https://[::ffff:192.0.2.1]")
    inspect("https://[::ffff:192.0.2.999]")
    inspect("https://[1:2:3:4:5:6:7:8]")
    inspect("https://[1:2:3:4:5:6:7]")
    inspect("https://[1:2:3:4:5:6:7::8]")
    inspect("https://[:::]")
    inspect("https://[1::2::3]")
    inspect("https://[abcdz::1]")
    inspect("https://[12345::1]")
    inspect("https://[::1]extra")
    inspect("https://[::1%eth0]extra]")
    inspect("https://[::1")
    inspect("https://[u]@example.org")
    inspect("https://")
    inspect("https:///path")
    inspect("https:opaque")
    inspect("//example.org")
    inspect("relative")
}
