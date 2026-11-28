// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

import java.util.Locale

object GameConfigTitle {
    fun normalize(raw: String): String? =
        raw.takeIf { it.matches(Regex("[0-9a-fA-F]{16}")) && it.any { c -> c != '0' } }
            ?.uppercase(Locale.ROOT)
}

data class GameConfigKey(val section: String, val key: String) {
    internal val identity get() = section.lowercase(Locale.ROOT) to key.lowercase(Locale.ROOT)
}

/** Deliberately match the native allowlist, not the global registry. */
class GameConfigOption<T : Any> internal constructor(
    section: String,
    key: String,
    default: T,
    parse: (String) -> T?,
    internal val valid: (T) -> Boolean
) {
    val descriptor = SettingDescriptor(key, section, default, { parse(it)?.takeIf(valid) })
    val address = GameConfigKey(section, key)

    internal fun load(values: SettingValues, raw: String, override: Boolean) {
        val value = descriptor.valueFromString(raw) ?: return
        if (override) values.setOverride(descriptor, value) else values.setGlobal(descriptor, value)
    }

    internal fun encoded(values: SettingValues): String =
        descriptor.valueToString(values.get(descriptor))
}

object GameConfigSchema {
    private fun integer(section: String, key: String, default: Int, range: IntRange) =
        GameConfigOption(section, key, default,
            { raw -> raw.takeIf { it.matches(Regex("-?[0-9]+")) }?.toIntOrNull() },
            { it in range })

    private fun boolean(key: String, default: Boolean) =
        GameConfigOption("Renderer", key, default, { raw ->
            when (raw) {
                "1", "true", "True", "TRUE" -> true
                "0", "false", "False", "FALSE" -> false
                else -> null
            }
        }, { true })

    private val decimal = Regex("[+-]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?")

    val cpuClock = integer("Core", "cpu_clock_percentage", 100, 5..400)
    val resolution = integer("Renderer", "resolution_factor", 1, 0..18)
    val frameLimiter = boolean("use_frame_limit", true)
    // Native frame_limit is double; preserve fractional manually authored limits.
    val frameLimit = GameConfigOption("Renderer", "frame_limit", 100.0,
        { raw -> raw.takeIf(decimal::matches)?.toDoubleOrNull() },
        { it.isFinite() && it in 0.0..1000.0 })
    val textureFilter = integer("Renderer", "texture_filter", 0, 0..5)
    val textureSampling = integer("Renderer", "texture_sampling", 0, 0..2)
    val linearFiltering = boolean("filter_mode", true)
    val integerScaling = boolean("use_integer_scaling", false)
    val volume = GameConfigOption("Audio", "volume", 1f,
        { raw -> raw.takeIf(decimal::matches)?.toFloatOrNull() },
        { it.isFinite() && it in 0f..1f })

    val options: List<GameConfigOption<*>> = listOf(
        cpuClock, resolution, frameLimiter, frameLimit, textureFilter, textureSampling,
        linearFiltering, integerScaling, volume
    )
}

/** Conservative single-line INI subset. Preserve unrelated lines; reject ambiguity. */
class GameConfigIni private constructor(
    private val lines: List<String>,
    private val entries: Map<Pair<String, String>, Pair<Int, String>>
) {
    fun get(key: GameConfigKey): String? = entries[key.identity]?.second

    fun withChanges(changes: Map<GameConfigKey, String?>): String {
        val allowed = GameConfigSchema.options.associateBy { it.address }
        require(changes.keys.all { it in allowed })
        val replacements = HashMap<Int, String?>()
        val additions = LinkedHashMap<String, MutableList<String>>()
        for ((key, value) in changes) {
            require(value == null || allowed.getValue(key).descriptor.valueFromString(value) != null)
            val index = entries[key.identity]?.first
            if (index != null) {
                replacements[index] = value?.let { key.key + " = " + it }
            } else if (value != null) {
                additions.getOrPut(key.section) { mutableListOf() }.add(key.key + " = " + value)
            }
        }
        val output = lines.mapIndexedNotNull { index, line ->
            if (replacements.containsKey(index)) replacements[index] else line
        }.toMutableList()
        for ((section, values) in additions) {
            if (output.isNotEmpty() && output.last().isNotEmpty()) output.add("")
            output.add("[" + section + "]")
            output.addAll(values)
        }
        return if (output.isEmpty()) "" else output.joinToString("\n", postfix = "\n")
    }

    companion object {
        private val supported = GameConfigSchema.options.map { it.address.identity }.toSet()

        fun parse(contents: String): GameConfigIni {
            val lines = contents.removePrefix("\uFEFF").lineSequence().toList().let {
                if (it.lastOrNull() == "") it.dropLast(1) else it
            }
            val entries = LinkedHashMap<Pair<String, String>, Pair<Int, String>>()
            var section: String? = null
            for ((index, original) in lines.withIndex()) {
                val line = original.trim()
                if (line.isEmpty() || line.startsWith(";") || line.startsWith("#")) continue
                if (line.startsWith("[")) {
                    val end = line.indexOf(']')
                    require(end > 1) { "Invalid INI section at line " + (index + 1) }
                    val tail = line.substring(end + 1).trim()
                    require(tail.isEmpty() || tail.startsWith(";")) { "Invalid INI section suffix" }
                    section = line.substring(1, end).trim()
                    require(section.isNotEmpty())
                    continue
                }
                require(section != null) { "INI value outside section at line " + (index + 1) }
                val split = line.indexOfAny(charArrayOf('=', ':'))
                require(split > 0) { "Unsupported INI syntax at line " + (index + 1) }
                val key = line.substring(0, split).trim()
                require(key.isNotEmpty())
                val identity = GameConfigKey(section, key).identity
                if (identity !in supported) continue
                val raw = line.substring(split + 1).trim()
                val comment = raw.indices.firstOrNull {
                    raw[it] == ';' && (it == 0 || raw[it - 1].isWhitespace())
                }
                val value = if (comment == null) raw else raw.substring(0, comment).trimEnd()
                require(!entries.containsKey(identity)) { "Duplicate game config key: " + key }
                entries[identity] = index to value
            }
            return GameConfigIni(lines, entries)
        }
    }
}

/** Detached title editor. Explicit changes never publish to ActiveSettingValues. */
class GameSettingsEditSession(rawTitleId: String, global: GameConfigIni, custom: GameConfigIni) {
    val titleId = requireNotNull(GameConfigTitle.normalize(rawTitleId))
    private val values = SettingValues(titleId)
    private var baseline = custom
    private val touched = LinkedHashSet<GameConfigOption<*>>()

    init {
        for (option in GameConfigSchema.options) {
            global.get(option.address)?.let { option.load(values, it, false) }
            custom.get(option.address)?.let { option.load(values, it, true) }
        }
    }

    private fun verify(option: GameConfigOption<*>) {
        require(option in GameConfigSchema.options) { "Setting is not in the native allowlist" }
    }

    fun <T : Any> get(option: GameConfigOption<T>): T {
        verify(option)
        return values.get(option.descriptor)
    }

    fun <T : Any> inherited(option: GameConfigOption<T>): T {
        verify(option)
        return values.getGlobal(option.descriptor)
    }

    fun hasOverride(option: GameConfigOption<*>): Boolean {
        verify(option)
        return values.hasOverride(option.descriptor)
    }

    fun <T : Any> set(option: GameConfigOption<T>, value: T) {
        verify(option)
        require(option.valid(value))
        values.setOverride(option.descriptor, value)
        touched.add(option)
    }

    fun clear(option: GameConfigOption<*>) {
        verify(option)
        values.clearOverride(option.descriptor)
        touched.add(option)
    }

    fun clearAll() = GameConfigSchema.options.forEach(::clear)

    fun pendingChanges(): Map<GameConfigKey, String?> =
        touched.mapNotNull { option ->
            val next = if (hasOverride(option)) option.encoded(values) else null
            if (next == baseline.get(option.address)) null else option.address to next
        }.toMap()

    internal fun saved(document: GameConfigIni) {
        baseline = document
        for (option in GameConfigSchema.options) {
            values.clearOverride(option.descriptor)
            document.get(option.address)?.let { option.load(values, it, true) }
        }
        touched.clear()
    }
}
