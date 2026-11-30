// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

package org.citra.citra_emu.features.updatechecker

import java.net.HttpURLConnection
import java.net.URL
import kotlin.time.Duration.Companion.seconds
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import org.citra.citra_emu.BuildConfig
import org.citra.citra_emu.utils.Log

object UpdateChecker {

    private fun getResponse(urlString: String): String? {
        var connection: HttpURLConnection? = null
        try {
            val url = URL(urlString)
            connection = url.openConnection() as HttpURLConnection
            connection.requestMethod = "GET"
            connection.connectTimeout = 15.seconds.inWholeMilliseconds.toInt()
            connection.readTimeout = 15.seconds.inWholeMilliseconds.toInt()

            if (connection.responseCode == HttpURLConnection.HTTP_OK) {
                return connection.inputStream.bufferedReader().use { it.readText() }
            } else {
                Log.error(
                    "[UpdateChecker] Failed to get HTTP response with HTTP response code ${connection.responseCode}"
                )
                return null
            }
        } catch (e: Exception) {
            Log.error(
                "[UpdateChecker] Failed to get HTTP response with Kotlin exception:\n" +
                    "Type: $e\n" +
                    "Message: ${e.message}"
            )
            return null
        } finally {
            connection?.disconnect()
        }
    }

    private val versionPattern = Regex("^yw-v([0-9]+)\\.([0-9]+)\\.([0-9]+)$")

    private fun version(tag: String): List<Int>? {
        val match = versionPattern.matchEntire(tag) ?: return null
        return match.groupValues.drop(1).map { it.toIntOrNull() ?: return null }
    }

    private fun newer(left: List<Int>, right: List<Int>): Boolean {
        for (i in 0..2) {
            if (left[i] != right[i]) return left[i] > right[i]
        }
        return false
    }

    fun getLatestRelease(includePrereleases: Boolean): String? {
        val current = version(BuildConfig.GIT_VERSION) ?: return null
        val response = getResponse(
            "https://api.github.com/repos/AlexanderGG-0520/alec-ofc-azhr/releases?per_page=100"
        ) ?: return null
        return try {
            val releases = Json.decodeFromString<JsonArray>(response).map { it.jsonObject }
            fun published(release: kotlinx.serialization.json.JsonObject) =
                release["draft"]?.jsonPrimitive?.booleanOrNull == false
            fun prerelease(release: kotlinx.serialization.json.JsonObject) =
                release["prerelease"]?.jsonPrimitive?.booleanOrNull == true
            fun tag(release: kotlinx.serialization.json.JsonObject) =
                release["tag_name"]?.jsonPrimitive?.content.orEmpty()
            val allowPrereleases = includePrereleases || releases.any {
                published(it) && tag(it) == BuildConfig.GIT_VERSION && prerelease(it)
            }
            var best = current
            var selected: String? = null
            for (release in releases) {
                if (!published(release) || (!allowPrereleases && prerelease(release))) continue
                if ((release["assets"] as? JsonArray).isNullOrEmpty()) continue
                val candidate = tag(release)
                val value = version(candidate) ?: continue
                if (newer(value, best)) {
                    best = value
                    selected = candidate
                }
            }
            selected
        } catch (e: Exception) {
            Log.error("[UpdateChecker] Invalid YW release metadata: $e")
            null
        }
    }
}
