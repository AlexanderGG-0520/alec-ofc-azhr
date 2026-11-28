// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

/** Immutable typed descriptor. A descriptor instance identifies one setting. */
class SettingDescriptor<T : Any>(
    val key: String,
    val section: String,
    val defaultValue: T,
    val valueFromString: (String) -> T?,
    val valueToString: (T) -> String = { it.toString() }
)

/** Value ownership is independent of the descriptor and of other settings instances. */
class SettingValues(val gameId: String? = null) {
    private val globalValues = HashMap<SettingDescriptor<*>, Any>()
    private val perGameOverrides = HashMap<SettingDescriptor<*>, Any>()

    @Suppress("UNCHECKED_CAST")
    fun <T : Any> getGlobal(setting: SettingDescriptor<T>): T =
        (globalValues[setting] as T?) ?: setting.defaultValue

    @Suppress("UNCHECKED_CAST")
    fun <T : Any> get(setting: SettingDescriptor<T>): T =
        (perGameOverrides[setting] as T?) ?: getGlobal(setting)

    fun <T : Any> setGlobal(setting: SettingDescriptor<T>, value: T) {
        globalValues[setting] = value
    }

    fun <T : Any> setOverride(setting: SettingDescriptor<T>, value: T) {
        require(!gameId.isNullOrEmpty()) { "A game scope is required for overrides" }
        perGameOverrides[setting] = value
    }

    fun hasOverride(setting: SettingDescriptor<*>): Boolean =
        perGameOverrides.containsKey(setting)

    fun clearOverride(setting: SettingDescriptor<*>) {
        perGameOverrides.remove(setting)
    }

    fun <T : Any> setByCurrentState(setting: SettingDescriptor<T>, value: T) {
        if (hasOverride(setting)) setOverride(setting, value) else setGlobal(setting, value)
    }

    fun <T : Any> readGlobal(setting: SettingDescriptor<T>, raw: String): Boolean {
        val value = setting.valueFromString(raw) ?: return false
        setGlobal(setting, value)
        return true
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
