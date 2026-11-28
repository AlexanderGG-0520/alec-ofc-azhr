// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

import org.junit.Test

class GameSettingsEditSessionTest {
    private val schema = GameConfigSchema
    private val id = "000400000012F900"
    private fun ini(text: String) = GameConfigIni.parse(text.trimIndent())

    @Test
    fun titleAndScope() {
        check(GameConfigTitle.normalize("000400000012f900") == id)
        check(GameConfigTitle.normalize("0000000000000000") == null)
        check(GameConfigTitle.normalize("../config.ini") == null)
        check(GameConfigTitle.normalize("123") == null)
        val global = ini("[Renderer]\nresolution_factor=2")
        val a = GameSettingsEditSession(id, global, ini(""))
        val b = GameSettingsEditSession("000400000016C700", global, ini(""))
        a.set(schema.resolution, 3)
        check(a.get(schema.resolution) == 3)
        check(b.get(schema.resolution) == 2)
        check(a.inherited(schema.resolution) == 2)
        check(runCatching { a.set(schema.resolution, 19) }.isFailure)
        val plugin = GameConfigOption("System", "plugin_loader_enabled", false,
            SettingValueParser::boolean, { true })
        check(runCatching { a.set(plugin, true) }.isFailure)
    }

    @Test
    fun inheritanceAndDeletion() {
        val global = ini("[Renderer]\nuse_frame_limit=false\nframe_limit=125.5")
        val custom = ini("[renderer]\nUSE_FRAME_LIMIT=true\nframe_limit=150.5")
        val session = GameSettingsEditSession(id, global, custom)
        check(session.get(schema.frameLimiter))
        check(session.get(schema.frameLimit) == 150.5)
        check(session.pendingChanges().isEmpty())
        session.clear(schema.frameLimit)
        check(session.get(schema.frameLimit) == 125.5)
        check(!session.hasOverride(schema.frameLimit))
        val updated = ini(custom.withChanges(session.pendingChanges()))
        check(updated.get(schema.frameLimit.address) == null)
        check(updated.get(schema.frameLimiter.address) == "true")
        session.saved(updated)
        check(session.pendingChanges().isEmpty())
        session.clearAll()
        check(session.pendingChanges() == mapOf(schema.frameLimiter.address to null))
    }

    @Test
    fun invalidValuesAndPreservedUnrelatedKeys() {
        val global = ini("[Audio]\nvolume=0.4")
        val custom = ini("""
            ; keep comment
            [Audio]
            volume=NaN
            [Renderer]
            texture_filter=99
            [System]
            plugin_loader_enabled=true
        """)
        val session = GameSettingsEditSession(id, global, custom)
        check(session.get(schema.volume) == 0.4f)
        check(!session.hasOverride(schema.volume))
        check(session.get(schema.textureFilter) == 0)
        check(session.pendingChanges().isEmpty())
        session.set(schema.volume, 0.75f)
        val output = custom.withChanges(session.pendingChanges())
        check("; keep comment" in output)
        check("plugin_loader_enabled=true" in output)
        check("texture_filter=99" in output)
        check(ini(output).get(schema.volume.address) == "0.75")
        check(runCatching { ini("[Audio]\nvolume=0.1\nVOLUME=0.2") }.isFailure)
        check(runCatching { ini("[Audio\nvolume=0.1") }.isFailure)
        check(runCatching { session.set(schema.volume, Float.NaN) }.isFailure)
    }

    @Test
    fun mergeWithLatestFileAndExplicitEqualOverride() {
        val global = ini("[Renderer]\nresolution_factor=2")
        val session = GameSettingsEditSession(id, global, ini(""))
        session.set(schema.resolution, 2)
        check(session.hasOverride(schema.resolution))
        val latest = ini("[Audio]\nvolume=0.6")
        val updated = ini(latest.withChanges(session.pendingChanges()))
        check(updated.get(schema.resolution.address) == "2")
        check(updated.get(schema.volume.address) == "0.6")
        session.saved(updated)
        check(session.get(schema.volume) == 0.6f)
        check(session.pendingChanges().isEmpty())
    }
}
