package org.ziranlang.pendingalarms.test

import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject

private data class HueLight(val id: String, val name: String)

private fun lights(items: JSONObject): List<HueLight> {
    return items.keys().asSequence().filter { it.toIntOrNull() != null }.mapNotNull { id ->
        val item = items.getJSONObject(id)
        if (item.getJSONObject("state").has("bri")) HueLight(id, item.getString("name")) else null
    }.sortedBy { it.name }.toList()
}

fun checkHueResponses() {
    val entries = JSONArray("""[{"success":{"username":"A-12"}},{"error":{"type":"101"}}]""")
    check(entries.length() == 2)
    check(entries.getJSONObject(0).getJSONObject("success").getString("username") == "A-12")
    check(entries.getJSONObject(0).optJSONObject("error") == null)
    check(entries.getJSONObject(1).optJSONObject("error")!!.optInt("type") == 101)
    val items = JSONObject("""{"4":{"state":{"bri":0},"name":"Zoo"},"other":{},
        "3":{"state":{}},"5":{"state":{"bri":5},"name":"Art"}}""")
    val result = lights(items)
    check(result.size == 2 && result[0].name == "Art" && result[1].id == "4")
    val fields = JSONObject("""{"empty":null,"invalid":false,"type":1}""")
    check(fields.has("empty") && !fields.has("toString"))
    check(fields.optInt("invalid", -1) == -1 && fields.optInt("type") == 1)
    try {
        JSONObject("[")
        error("Malformed response accepted")
    } catch (_: JSONException) {}
    try {
        entries.getJSONObject(2)
        error("Missing response accepted")
    } catch (_: JSONException) {}
    try {
        fields.getString("username")
        error("Missing username accepted")
    } catch (_: JSONException) {}
}
