// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

import org.junit.Test

class RtcTimeValueTest {
    @Test
    fun parsesEpochAndLegacyUtcTime() {
        check(RtcTimeValue.parse("946684801") == 946684801L)
        check(RtcTimeValue.parse("2000-01-01 00:00:01") == 946684801L)
        check(RtcTimeValue.parse("2000-01-01 13:00:00") == 946731600L)
        check(RtcTimeValue.parse(" 946684801 ") == 946684801L)
    }

    @Test
    fun invalidValuesUseDefaultWithoutChangingRawValue() {
        for (raw in listOf("", " ", "invalid", "2026-02-30 12:00:00",
            "2026-01-01 24:00:00", "9223372036854775807", "-1", "4133980800")) {
            check(RtcTimeValue.parse(raw) == null)
            check(RtcTimeValue.secondsOrDefault(raw) == RtcTimeValue.DEFAULT_SECONDS)
        }
    }

    @Test
    fun blankGeneratedIniDoesNotOverwriteDefaultsOrUnrelatedSettings() {
        val clock = SettingDescriptor(
            "init_time", "System", RtcTimeValue.DEFAULT_SECONDS.toString(),
            { raw -> raw.takeIf { RtcTimeValue.parse(it) != null } }
        )
        val plugin = SettingDescriptor("plugin_loader", "System", false, SettingValueParser::boolean)
        val values = SettingValues()
        check(values.readGlobal(plugin, "true"))
        check(!values.readGlobal(clock, ""))
        check(values.get(clock) == RtcTimeValue.DEFAULT_SECONDS.toString())
        check(values.get(plugin))
        check(values.readGlobal(clock, "946684801"))
        check(!values.readGlobal(clock, "invalid"))
        check(values.get(clock) == "946684801")
        val editor = GlobalSettingsEditSession(initial = values)
        RtcTimeValue.secondsOrDefault(editor.values.get(clock))
        check(editor.pendingWrites().isEmpty())
    }
}
