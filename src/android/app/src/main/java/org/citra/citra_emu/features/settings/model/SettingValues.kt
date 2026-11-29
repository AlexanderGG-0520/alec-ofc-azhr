// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

import java.time.LocalDateTime
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.time.format.DateTimeParseException
import java.time.format.ResolverStyle
import java.util.Locale

/** Immutable typed descriptor. A descriptor instance identifies one setting. */
class SettingDescriptor<T : Any>(
    val key: String,
    val section: String,
    val defaultValue: T,
    val valueFromString: (String) -> T?,
    val valueToString: (T) -> String = { it.toString() },
    val allowOverride: Boolean = true,
    val copyValue: (T) -> T = { it }
)

/** Value ownership is independent of the descriptor and of other settings instances. */
class SettingValues(val gameId: String? = null) {
    private val globalValues = HashMap<SettingDescriptor<*>, Any>()
    private val perGameOverrides = HashMap<SettingDescriptor<*>, Any>()

    @Synchronized
    @Suppress("UNCHECKED_CAST")
    fun <T : Any> getGlobal(setting: SettingDescriptor<T>): T =
        setting.copyValue((globalValues[setting] as T?) ?: setting.defaultValue)

    @Synchronized
    @Suppress("UNCHECKED_CAST")
    fun <T : Any> get(setting: SettingDescriptor<T>): T =
        (perGameOverrides[setting] as T?)?.let(setting.copyValue) ?: getGlobal(setting)

    @Synchronized
    fun <T : Any> setGlobal(setting: SettingDescriptor<T>, value: T) {
        globalValues[setting] = setting.copyValue(value)
    }

    @Synchronized
    fun <T : Any> setOverride(setting: SettingDescriptor<T>, value: T) {
        require(!gameId.isNullOrEmpty()) { "A game scope is required for overrides" }
        require(setting.allowOverride) { "This setting is global-only" }
        perGameOverrides[setting] = setting.copyValue(value)
    }

    @Synchronized
    fun hasOverride(setting: SettingDescriptor<*>): Boolean =
        perGameOverrides.containsKey(setting)

    @Synchronized
    fun clearOverride(setting: SettingDescriptor<*>) {
        perGameOverrides.remove(setting)
    }

    @Synchronized
    fun <T : Any> setByCurrentState(setting: SettingDescriptor<T>, value: T) {
        if (hasOverride(setting)) setOverride(setting, value) else setGlobal(setting, value)
    }

    @Synchronized
    fun <T : Any> readGlobal(setting: SettingDescriptor<T>, raw: String): Boolean {
        val value = setting.valueFromString(raw) ?: return false
        setGlobal(setting, value)
        return true
    }

    /** Detached snapshot; descriptors are shared, values are not. */
    @Synchronized
    fun copyForEditing(): SettingValues = SettingValues(gameId).also { copy ->
        // Stored values are defensively copied on access and replacement.
        copy.globalValues.putAll(globalValues)
        copy.perGameOverrides.putAll(perGameOverrides)
    }

    @Synchronized
    internal fun changedGlobals(baseline: SettingValues): List<SettingWrite> {
        require(gameId == null && baseline.gameId == null)
        val before = baseline.snapshotGlobals()
        return globalValues.mapNotNull { (setting, value) ->
            if (value == (before[setting] ?: setting.defaultValue)) null
            else setting.toWrite(value)
        }
    }

    @Synchronized
    private fun snapshotGlobals(): Map<SettingDescriptor<*>, Any> = globalValues.toMap()

    /** Apply only global values changed by the editor, leaving unrelated live edits alone. */
    fun applyGlobalEdits(baseline: SettingValues, edited: SettingValues) {
        require(gameId == null && baseline.gameId == null && edited.gameId == null)
        val before = baseline.snapshotGlobals()
        val after = edited.snapshotGlobals()
        synchronized(this) {
            for ((setting, value) in after) {
                if (value != (before[setting] ?: setting.defaultValue)) {
                    globalValues[setting] = value
                }
            }
        }
    }
}

data class SettingWrite(val section: String, val key: String, val value: String)

@Suppress("UNCHECKED_CAST")
private fun <T : Any> SettingDescriptor<T>.toWrite(value: Any): SettingWrite =
    SettingWrite(section, key, valueToString(value as T))

/** Legacy accessors use this store until their callers take an explicit context. */
object ActiveSettingValues {
    val values = SettingValues()
}

/** A detached global editor; publish explicitly and only once. */
class GlobalSettingsEditSession(
    private val active: SettingValues = ActiveSettingValues.values,
    initial: SettingValues = active
) {
    private val baseline = initial.copyForEditing()
    val values = baseline.copyForEditing()
    private var committed = false

    init {
        require(active.gameId == null && initial.gameId == null)
    }

    fun pendingWrites(): List<SettingWrite> = values.changedGlobals(baseline)

    @Synchronized
    fun commit() {
        check(!committed)
        active.applyGlobalEdits(baseline, values)
        committed = true
    }
}

/** Pure parsing helpers; malformed input must not mutate an existing setting. */
object SettingValueParser {
    fun entry(line: String): Pair<String, String>? {
        val trimmed = line.trim()
        if (trimmed.startsWith("#") || trimmed.startsWith(";")) return null
        val separator = trimmed.indexOf('=')
        if (separator <= 0) return null
        val key = trimmed.substring(0, separator).trim()
        if (key.isEmpty()) return null
        return key to trimmed.substring(separator + 1).trim()
    }

    fun boolean(raw: String): Boolean? = when {
        raw.equals("true", ignoreCase = true) || raw == "1" -> true
        raw.equals("false", ignoreCase = true) || raw == "0" -> false
        else -> null
    }

    fun integer(raw: String): Int? = raw.toIntOrNull() ?: boolean(raw)?.let { if (it) 1 else 0 }

    fun float(raw: String): Float? = raw.toFloatOrNull()?.takeIf { it.isFinite() }

    fun intList(raw: String, canBeEmpty: Boolean): List<Int>? {
        if (raw.isBlank()) return if (canBeEmpty) emptyList() else null
        return raw.split(',').map { it.trim().toIntOrNull() ?: return null }
    }
}

// The Android date picker supports dates through 2100. Keep parsing pure so
// displaying an unset or corrupt RTC value cannot change the editor or the INI.
object RtcTimeValue {
    // Match the native Settings::values.init_time default.
    const val DEFAULT_SECONDS = 946681277L
    private val legacyFormat = DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm:ss", Locale.ROOT)
        .withResolverStyle(ResolverStyle.STRICT)
    private val supportedSeconds = 0L..4133980799L

    fun parse(raw: String): Long? {
        val text = raw.trim()
        val seconds = text.toLongOrNull() ?: try {
            LocalDateTime.parse(text, legacyFormat).toEpochSecond(ZoneOffset.UTC)
        } catch (_: DateTimeParseException) {
            return null
        }
        return seconds.takeIf { it in supportedSeconds }
    }

    fun secondsOrDefault(raw: String): Long = parse(raw) ?: DEFAULT_SECONDS
}
