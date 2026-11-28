// Copyright 2023-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.utils

import android.content.Context
import android.net.Uri
import androidx.documentfile.provider.DocumentFile
import java.io.FileNotFoundException
import java.io.IOException
import java.util.TreeMap
import org.citra.citra_emu.CitraApplication
import org.citra.citra_emu.R
import org.citra.citra_emu.features.settings.model.AbstractSetting
import org.citra.citra_emu.features.settings.model.ActiveSettingValues
import org.citra.citra_emu.features.settings.model.BooleanSetting
import org.citra.citra_emu.features.settings.model.FloatSetting
import org.citra.citra_emu.features.settings.model.GameConfigIni
import org.citra.citra_emu.features.settings.model.GameConfigTitle
import org.citra.citra_emu.features.settings.model.GameSettingsEditSession
import org.citra.citra_emu.features.settings.model.IntListSetting
import org.citra.citra_emu.features.settings.model.IntSetting
import org.citra.citra_emu.features.settings.model.ScaledFloatSetting
import org.citra.citra_emu.features.settings.model.SettingDescriptor
import org.citra.citra_emu.features.settings.model.SettingSection
import org.citra.citra_emu.features.settings.model.SettingValueParser
import org.citra.citra_emu.features.settings.model.SettingValues
import org.citra.citra_emu.features.settings.model.SettingWrite
import org.citra.citra_emu.features.settings.model.Settings.SettingsSectionMap
import org.citra.citra_emu.features.settings.model.StringSetting
import org.citra.citra_emu.features.settings.ui.SettingsActivityView
import org.citra.citra_emu.utils.BiMap
import org.citra.citra_emu.utils.DirectoryInitialization.userDirectory
import org.citra.citra_emu.utils.Log
import org.ini4j.Wini

/**
 * Contains static methods for interacting with .ini files in which settings are stored.
 */
object SettingsFile {
    const val FILE_NAME_CONFIG = "config"

    private var sectionsMap = BiMap<String?, String?>()

    // Enum accessors now use the same stable typed descriptors as the parser.
    private class LegacyBinding<T : Any>(
        val descriptor: SettingDescriptor<T>,
        val setting: AbstractSetting
    ) {
        fun parse(values: SettingValues, raw: String): Boolean =
            values.readGlobal(descriptor, raw)

        fun apply(values: SettingValues, section: SettingSection) {
            ActiveSettingValues.values.setGlobal(descriptor, values.getGlobal(descriptor))
            section.putSetting(setting)
        }
    }

    // Preserve legacy priority for duplicate keys (e.g. use_frame_limit).
    private val bindings: List<LegacyBinding<*>> by lazy {
        BooleanSetting.values().map { LegacyBinding(it.descriptor, it) } +
            IntSetting.values().map { LegacyBinding(it.descriptor, it) } +
            ScaledFloatSetting.values().map { LegacyBinding(it.descriptor, it) } +
            FloatSetting.values().map { LegacyBinding(it.descriptor, it) } +
            StringSetting.values().map { LegacyBinding(it.descriptor, it) } +
            IntListSetting.values().map { LegacyBinding(it.descriptor, it) }
    }

    private class ParsedSettings(
        val sections: HashMap<String, SettingSection?>,
        val values: SettingValues,
        val pending: List<Pair<SettingSection, LegacyBinding<*>>>
    )

    fun readGlobalValues(view: SettingsActivityView): SettingValues? =
        try {
            readValues(getSettingsFile(FILE_NAME_CONFIG), view)
        } catch (e: Exception) {
            Log.error("[SettingsFile] Unable to open global config: ${e.message}")
            view.onSettingsFileNotFound()
            null
        }

    /** Merge changed keys into the current file; preserve unknown and unrelated keys. */
    fun saveGlobalEdits(changes: List<SettingWrite>, view: SettingsActivityView): Boolean {
        if (changes.isEmpty()) return true
        return try {
            val ini = getSettingsFile(FILE_NAME_CONFIG)
            val resolver = CitraApplication.appContext.contentResolver
            val writer = resolver.openInputStream(ini.uri)?.use { Wini(it) }
                ?: throw FileNotFoundException("No input stream for settings")
            for (change in changes) {
                writer.put(change.section, change.key, change.value)
            }
            val output = resolver.openOutputStream(ini.uri, "wt")
                ?: throw IOException("No output stream for settings")
            output.use {
                writer.store(it)
                it.flush()
            }
            true
        } catch (e: Exception) {
            Log.error("[SettingsFile] Unable to save global edits: ${e.message}")
            view.showToastMessage(
                CitraApplication.appContext.getString(R.string.error_saving, FILE_NAME_CONFIG, e.message),
                false
            )
            false
        }
    }

    private fun customDirectory(create: Boolean): DocumentFile? {
        val root = DocumentFile.fromTreeUri(CitraApplication.appContext, Uri.parse(userDirectory))
            ?: throw IOException("User directory unavailable")
        val config = root.findFile("config")?.takeIf { it.isDirectory }
            ?: throw IOException("Config directory unavailable")
        val existing = config.findFile("custom")
        if (existing != null) {
            if (!existing.isDirectory) throw IOException("Custom config path is not a directory")
            return existing
        }
        if (!create) return null
        return config.createDirectory("custom")?.takeIf { it.name == "custom" && it.isDirectory }
            ?: throw IOException("Unable to create custom config directory")
    }

    private fun readText(file: DocumentFile): String {
        if (!file.isFile) throw IOException("Config path is not a file")
        return CitraApplication.appContext.contentResolver.openInputStream(file.uri)
            ?.bufferedReader(Charsets.UTF_8)?.use { it.readText() }
            ?: throw IOException("Unable to read config")
    }

    fun openGameEditor(gameId: String, view: SettingsActivityView): GameSettingsEditSession? =
        openGameEditor(gameId) { view.onSettingsFileNotFound() }

    @Synchronized
    fun openGameEditor(gameId: String, onError: (Exception) -> Unit): GameSettingsEditSession? {
        return try {
            val id = requireNotNull(GameConfigTitle.normalize(gameId)) { "Invalid title ID" }
            val global = GameConfigIni.parse(readText(getSettingsFile(FILE_NAME_CONFIG)))
            val file = customDirectory(false)?.findFile("$id.ini")
            val custom = GameConfigIni.parse(file?.let(::readText).orEmpty())
            GameSettingsEditSession(id, global, custom)
        } catch (e: Exception) {
            Log.error("[SettingsFile] Unable to open per-game config: " + e.message)
            onError(e)
            null
        }
    }

    /** Merge explicit edits into the latest per-title file, never config.ini. */
    fun saveGameEdits(session: GameSettingsEditSession, view: SettingsActivityView): Boolean =
        saveGameEdits(session) { e ->
            view.showToastMessage(
                CitraApplication.appContext.getString(R.string.error_saving, session.titleId, e.message),
                false
            )
        }

    @Synchronized
    fun saveGameEdits(session: GameSettingsEditSession, onError: (Exception) -> Unit): Boolean {
        val changes = session.pendingChanges()
        if (changes.isEmpty()) return true
        return try {
            val id = requireNotNull(GameConfigTitle.normalize(session.titleId))
            val name = "$id.ini"
            val existing = customDirectory(false)?.findFile(name)
            val current = GameConfigIni.parse(existing?.let(::readText).orEmpty())
            val content = current.withChanges(changes)
            val updated = GameConfigIni.parse(content)
            if (existing == null && changes.values.all { it == null }) {
                session.saved(updated)
                return true
            }
            val file = existing ?: customDirectory(true)?.createFile("application/octet-stream", name)
                ?: throw IOException("Unable to create per-game config")
            if (file.name != name || !file.isFile) throw IOException("Unexpected per-game filename")
            val resolver = CitraApplication.appContext.contentResolver
            val output = resolver.openOutputStream(file.uri, "wt")
                ?: throw IOException("Unable to write per-game config")
            output.bufferedWriter(Charsets.UTF_8).use { it.write(content) }
            session.saved(updated)
            true
        } catch (e: Exception) {
            Log.error("[SettingsFile] Unable to save per-game config: " + e.message)
            onError(e)
            false
        }
    }

    /** Parse without changing the active settings or legacy enum accessors. */
    fun readValues(ini: DocumentFile, view: SettingsActivityView? = null): SettingValues? =
        parseFile(ini, false, view)?.values

    /**
     * Reads a given .ini file from disk and returns it as a HashMap of Settings, themselves
     * effectively a HashMap of key/value settings. If unsuccessful, outputs an error telling why it
     * failed.
     *
     * @param ini          The ini file to load the settings from
     * @param isCustomGame
     * @param view         The current view.
     * @return An Observable that emits a HashMap of the file's contents, then completes.
     */
    fun readFile(
        ini: DocumentFile,
        isCustomGame: Boolean,
        view: SettingsActivityView?
    ): HashMap<String, SettingSection?> {
        require(!isCustomGame) { "Use openGameEditor for per-title settings" }
        val parsed = parseFile(ini, false, view) ?: return SettingsSectionMap()
        // Legacy callers still explicitly publish after a successful read.
        for ((section, binding) in parsed.pending) {
            binding.apply(parsed.values, section)
        }
        return parsed.sections
    }

    private fun parseFile(
        ini: DocumentFile,
        isCustomGame: Boolean,
        view: SettingsActivityView?
    ): ParsedSettings? {
        val sections: HashMap<String, SettingSection?> = SettingsSectionMap()
        val values = SettingValues()
        val pending = mutableListOf<Pair<SettingSection, LegacyBinding<*>>>()
        try {
            val context: Context = CitraApplication.appContext
            val inputStream = context.contentResolver.openInputStream(ini.uri)
                ?: throw FileNotFoundException("No input stream for settings")
            inputStream.bufferedReader().use { reader ->
                var current: SettingSection? = null
                reader.forEachLine { rawLine ->
                    val line = rawLine.trim()
                    if (line.startsWith("[") && line.endsWith("]")) {
                        val section = sectionFromLine(line, isCustomGame)
                        current = sections[section.name] ?: section
                        // SettingsSectionMap creates missing entries on access; use
                        // the actual stored section so repeated headers merge.
                        sections[section.name] = current
                    } else {
                        val section = current ?: return@forEachLine
                        val (key, rawValue) = SettingValueParser.entry(line) ?: return@forEachLine
                        val binding = bindings.firstOrNull { it.descriptor.key == key }
                            ?: return@forEachLine
                        if (binding.parse(values, rawValue)) {
                            pending.add(section to binding)
                        }
                    }
                }
            }
        } catch (e: FileNotFoundException) {
            Log.error("[SettingsFile] File not found: " + ini.uri + e.message)
            view?.onSettingsFileNotFound()
            return null
        } catch (e: IOException) {
            Log.error("[SettingsFile] Error reading from: " + ini.uri + e.message)
            view?.onSettingsFileNotFound()
            return null
        }
        return ParsedSettings(sections, values, pending)
    }

    fun readFile(fileName: String, view: SettingsActivityView?): HashMap<String, SettingSection?> =
        readFile(getSettingsFile(fileName), false, view)

    fun readFile(fileName: String): HashMap<String, SettingSection?> = readFile(fileName, null)

    /**
     * Saves a Settings HashMap to a given .ini file on disk. If unsuccessful, outputs an error
     * telling why it failed.
     *
     * @param fileName The target filename without a path or extension.
     * @param sections The HashMap containing the Settings we want to serialize.
     * @param view     The current view.
     */
    fun saveFile(
        fileName: String,
        sections: TreeMap<String, SettingSection?>,
        view: SettingsActivityView
    ) {
        val ini = getSettingsFile(fileName)
        try {
            val context: Context = CitraApplication.appContext
            val inputStream = context.contentResolver.openInputStream(ini.uri)
            val writer = Wini(inputStream)
            val keySet: Set<String> = sections.keys
            for (key in keySet) {
                val section = sections[key]
                writeSection(writer, section!!)
            }
            inputStream!!.close()
            val outputStream = context.contentResolver.openOutputStream(ini.uri, "wt")
            writer.store(outputStream)
            outputStream!!.flush()
            outputStream.close()
        } catch (e: Exception) {
            Log.error("[SettingsFile] File not found: $fileName.ini: ${e.message}")
            view.showToastMessage(
                CitraApplication.appContext
                    .getString(R.string.error_saving, fileName, e.message),
                false
            )
        }
    }

    fun saveFile(fileName: String, setting: AbstractSetting) {
        val ini = getSettingsFile(fileName)
        try {
            val context: Context = CitraApplication.appContext
            val inputStream = context.contentResolver.openInputStream(ini.uri)
            val writer = Wini(inputStream)
            writer.put(setting.section, setting.key, setting.valueAsString)
            inputStream!!.close()
            val outputStream = context.contentResolver.openOutputStream(ini.uri, "wt")
            writer.store(outputStream)
            outputStream!!.flush()
            outputStream.close()
        } catch (e: Exception) {
            Log.error("[SettingsFile] File not found: $fileName.ini: ${e.message}")
        }
    }

    private fun mapSectionNameFromIni(generalSectionName: String): String? =
        if (sectionsMap.getForward(generalSectionName) != null) {
            sectionsMap.getForward(generalSectionName)
        } else {
            generalSectionName
        }

    private fun mapSectionNameToIni(generalSectionName: String): String =
        if (sectionsMap.getBackward(generalSectionName) != null) {
            sectionsMap.getBackward(generalSectionName).toString()
        } else {
            generalSectionName
        }

    fun getSettingsFile(fileName: String): DocumentFile {
        val root = DocumentFile.fromTreeUri(CitraApplication.appContext, Uri.parse(userDirectory))
        val configDirectory = root!!.findFile("config")
        return configDirectory!!.findFile("$fileName.ini")!!
    }

    private fun sectionFromLine(line: String, isCustomGame: Boolean): SettingSection {
        var sectionName: String = line.substring(1, line.length - 1)
        if (isCustomGame) {
            sectionName = mapSectionNameToIni(sectionName)
        }
        return SettingSection(sectionName)
    }

    /**
     * Writes the contents of a Section HashMap to disk.
     *
     * @param parser  A Wini pointed at a file on disk.
     * @param section A section containing settings to be written to the file.
     */
    private fun writeSection(parser: Wini, section: SettingSection) {
        // Write the section header.
        val header = section.name

        // Write this section's values.
        val settings = section.settings
        val keySet: Set<String> = settings.keys
        for (key in keySet) {
            val setting = settings[key]
            parser.put(header, setting!!.key, setting.valueAsString)
        }
    }
}
