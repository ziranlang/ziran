package xyz.waozi.sleep

fun main() {
    println(radioAddress("https://example.org"))
    println(radioAddress("HTTPS://EXAMPLE.org:443/sound%20stream?q=1"))
    println(radioAddress("https://[::1]:65535/"))
    println(radioAddress("https://example.org:1/"))
    println(radioAddress("https://example.org:0/"))
    println(radioAddress("https://example.org:65536/"))
    println(radioAddress("https://example.org:/"))
    println(radioAddress("https://example.org/#"))
    println(radioAddress("https://user:pass@example.org"))
    println(radioAddress("https://@example.org"))
    println(radioAddress("https://bad host"))
    println(radioAddress("https://example.org/%GG"))
    println(radioAddress("http://example.org"))
    println(radioAddress("https:relative"))
    println(radioAddress("//example.org"))
    println(radioAddress(""))
}
