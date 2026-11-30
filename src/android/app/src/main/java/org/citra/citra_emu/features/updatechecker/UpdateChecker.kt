// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

package org.citra.citra_emu.features.updatechecker

import android.content.Context
import android.content.pm.PackageManager
import java.io.File
import java.net.HttpURLConnection
import java.security.MessageDigest
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import java.net.URL
import kotlin.time.Duration.Companion.seconds
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.longOrNull
import org.citra.citra_emu.BuildConfig
import org.citra.citra_emu.utils.Log

object UpdateChecker {

    private fun getResponse(urlString: String): String? {
        var connection: HttpURLConnection? = null
        try {
            val url = URL(urlString)
            connection = url.openConnection() as HttpURLConnection
            connection.requestMethod = "GET"
            connection.instanceFollowRedirects = false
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

    /** Returns only a verified newer vanilla APK for the installed application. */
    suspend fun downloadApk(context: Context, tag: String): File {
        val current = version(BuildConfig.GIT_VERSION) ?: error("Not a release build")
        val target = version(tag) ?: error("Invalid release tag")
        require(newer(target, current))
        val response = getResponse(
            "https://api.github.com/repos/AlexanderGG-0520/alec-ofc-azhr/releases/tags/$tag"
        ) ?: error("Could not obtain release metadata")
        val release = Json.parseToJsonElement(response).jsonObject
        require(release["draft"]?.jsonPrimitive?.booleanOrNull == false)
        require(release["tag_name"]?.jsonPrimitive?.content == tag)
        val assets = release["assets"] as? JsonArray ?: error("Missing release assets")
        val candidates = assets.map { it.jsonObject }.filter {
            val name = it["name"]?.jsonPrimitive?.content.orEmpty()
            name == "azahar-$tag-android-arm64.apk"
        }
        val asset = candidates.singleOrNull() ?: error("No unique vanilla APK")
        val url = asset["browser_download_url"]?.jsonPrimitive?.content ?: error("Missing URL")
        val expected = asset["digest"]?.jsonPrimitive?.content.orEmpty()
        require(Regex("^sha256:[0-9a-fA-F]{64}$").matches(expected))
        val size = asset["size"]?.jsonPrimitive?.longOrNull ?: error("Missing size")
        require(size in 1L..1_073_741_824L)
        val initial = URL(url)
        require(initial.protocol == "https" && initial.host == "github.com" &&
            initial.userInfo == null && initial.port in listOf(-1, 443) &&
            initial.query == null && initial.ref == null &&
            initial.path == "/AlexanderGG-0520/alec-ofc-azhr/releases/download/$tag/azahar-$tag-android-arm64.apk")
        val directory = File(context.cacheDir, "yw-updates")
        check(directory.isDirectory || directory.mkdirs())
        val temporary = File.createTempFile("download-", ".apk", directory)
        var success = false
        try {
            var next = initial
            var connection: HttpURLConnection? = null
            try {
                for (redirect in 0..5) {
                    currentCoroutineContext().ensureActive()
                    require(next.protocol == "https" && next.host in setOf(
                        "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com"
                    ))
                    val request = next.openConnection() as HttpURLConnection
                    connection = request
                    request.instanceFollowRedirects = false
                    request.connectTimeout = 15_000
                    request.readTimeout = 30_000
                    val status = request.responseCode
                    if (status == HttpURLConnection.HTTP_OK) break
                    require(status in setOf(301, 302, 303, 307, 308))
                    val location = request.getHeaderField("Location") ?: error("Missing redirect")
                    next = URL(next, location)
                    request.disconnect()
                    connection = null
                }
                val request = connection ?: error("Too many redirects")
                require(request.responseCode == HttpURLConnection.HTTP_OK)
                val digest = MessageDigest.getInstance("SHA-256")
                var written = 0L
                request.inputStream.use { input ->
                    temporary.outputStream().use { output ->
                        val buffer = ByteArray(64 * 1024)
                        while (true) {
                            currentCoroutineContext().ensureActive()
                            val count = input.read(buffer)
                            if (count < 0) break
                            written += count
                            require(written <= size)
                            digest.update(buffer, 0, count)
                            output.write(buffer, 0, count)
                        }
                    }
                }
                val actual = digest.digest().joinToString("") { "%02x".format(it.toInt() and 0xff) }
                require(written == size && actual.equals(expected.substringAfter(':'), true))
            } finally {
                connection?.disconnect()
            }
            val pm = context.packageManager
            @Suppress("DEPRECATION")
            val archive = pm.getPackageArchiveInfo(temporary.absolutePath, PackageManager.GET_SIGNING_CERTIFICATES)
                ?: error("Invalid APK")
            @Suppress("DEPRECATION")
            val installed = pm.getPackageInfo(context.packageName, PackageManager.GET_SIGNING_CERTIFICATES)
            require(archive.packageName == installed.packageName)
            require(archive.longVersionCode > installed.longVersionCode)
            val installedSigners = installed.signingInfo?.apkContentsSigners?.toSet()
                ?: error("Missing installed signer")
            val archiveSigners = archive.signingInfo?.apkContentsSigners?.toSet()
                ?: error("Missing APK signer")
            require(installedSigners.isNotEmpty() && installedSigners == archiveSigners)
            currentCoroutineContext().ensureActive()
            val result = File(directory, "update.apk")
            check(temporary.renameTo(result))
            success = true
            return result
        } finally {
            if (!success) temporary.delete()
        }
    }
}
