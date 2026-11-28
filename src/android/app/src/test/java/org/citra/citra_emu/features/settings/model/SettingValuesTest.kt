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
}
