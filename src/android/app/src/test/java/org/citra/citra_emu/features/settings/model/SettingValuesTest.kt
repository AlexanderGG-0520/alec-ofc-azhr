// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

import org.junit.Test

class SettingValuesTest {
    @Test
    fun isolatedValuesAndOverrides() {
        val option = SettingDescriptor("enabled", "System", false, SettingValueParser::boolean)
        val a = SettingValues("title-a")
        val b = SettingValues("title-b")
        check(a.get(option) == false)
        check(a.readGlobal(option, "1"))
        check(a.get(option))
        check(!b.get(option))
        a.setOverride(option, false)
        check(!a.get(option) && a.getGlobal(option))
        a.setByCurrentState(option, true)
        check(a.get(option) && a.hasOverride(option))
        a.clearOverride(option)
        check(a.get(option))
        check(!a.readGlobal(option, "garbage") && a.get(option))
        check(runCatching { SettingValues().setOverride(option, true) }.isFailure)
    }

    @Test
    fun iniParsingAndMalformedValues() {
        check(SettingValueParser.entry("token=a=b==") == ("token" to "a=b=="))
        check(SettingValueParser.entry("token=") == ("token" to ""))
        check(SettingValueParser.entry("; token=x") == null)
        check(SettingValueParser.integer("true") == 1)
        check(SettingValueParser.integer("garbage") == null)
        check(SettingValueParser.float("NaN") == null)
        check(SettingValueParser.intList("1, 2,3", false) == listOf(1, 2, 3))
        check(SettingValueParser.intList("1,x", true) == null)
        check(SettingValueParser.intList("", true) == emptyList<Int>())
        check(SettingValueParser.intList("", false) == null)
    }
    @Test
    fun detachedEditorPublishesOnlyChangedGlobalValues() {
        val volume = SettingDescriptor("volume", "Audio", 1f, SettingValueParser::float)
        val turbo = SettingDescriptor("turbo", "Core", 200, SettingValueParser::integer)
        val active = SettingValues()
        active.setGlobal(volume, 0.5f)
        val editor = GlobalSettingsEditSession(active)
        editor.values.setGlobal(volume, 0.75f)
        active.setGlobal(turbo, 300)
        check(active.get(volume) == 0.5f)
        check(editor.values.get(turbo) == 200)
        editor.commit()
        check(active.get(volume) == 0.75f)
        check(active.get(turbo) == 300)
        check(runCatching { editor.commit() }.isFailure)
    }

    @Test
    fun globalOnlyAndListValuesRemainIsolated() {
        val restricted = SettingDescriptor(
            "plugin", "System", false, SettingValueParser::boolean, allowOverride = false
        )
        val game = SettingValues("title-a")
        check(runCatching { game.setOverride(restricted, true) }.isFailure)
        check(!game.get(restricted))

        val list = SettingDescriptor(
            "combo", "Controls", emptyList<Int>(),
            { SettingValueParser.intList(it, true) }, copyValue = { it.toList() }
        )
        val active = SettingValues()
        val input = mutableListOf(1, 2)
        active.setGlobal(list, input)
        val copy = active.copyForEditing()
        input.add(3)
        check(active.get(list) == listOf(1, 2))
        copy.setGlobal(list, listOf(4))
        check(active.get(list) == listOf(1, 2))
        check(copy.get(list) == listOf(4))
    }
    @Test
    fun editorWritesOnlyChangedKeysFromDetachedDiskBaseline() {
        val volume = SettingDescriptor("volume", "Audio", 1f, SettingValueParser::float)
        val other = SettingDescriptor("other", "Core", 200, SettingValueParser::integer)
        val active = SettingValues()
        val disk = SettingValues()
        disk.setGlobal(volume, 0.5f)
        val session = GlobalSettingsEditSession(active, disk)
        check(session.pendingWrites().isEmpty())
        check(active.get(volume) == 1f)
        session.values.setGlobal(volume, 0.75f)
        active.setGlobal(other, 300)
        check(session.pendingWrites() == listOf(SettingWrite("Audio", "volume", "0.75")))
        check(active.get(volume) == 1f)
        session.commit()
        check(active.get(volume) == 0.75f)
        check(active.get(other) == 300)
    }
}
