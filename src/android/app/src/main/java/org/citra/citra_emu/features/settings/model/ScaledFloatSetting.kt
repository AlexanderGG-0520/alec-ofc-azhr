// Copyright 2023-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

import org.citra.citra_emu.features.settings.SettingKeys

enum class ScaledFloatSetting(
    override val key: String,
    override val section: String,
    override val defaultValue: Float,
    override val scale: Int
) : ScaledFloatValueSetting {
    AUDIO_VOLUME(SettingKeys.volume(), Settings.SECTION_AUDIO, 1.0f, 100);

    val descriptor = SettingDescriptor(
        key, section, defaultValue,
        { raw -> SettingValueParser.float(raw)?.takeIf { (it * scale).isFinite() } }
    )

    override var float: Float
        get() = ActiveSettingValues.values.get(descriptor) * scale
        set(value) = ActiveSettingValues.values.setGlobal(descriptor, value / scale)

    override val valueAsString: String get() = (float / scale).toString()

    override val isRuntimeEditable: Boolean
        get() {
            for (setting in NOT_RUNTIME_EDITABLE) {
                if (setting == this) {
                    return false
                }
            }
            return true
        }

    companion object {
        private val NOT_RUNTIME_EDITABLE = emptyList<ScaledFloatSetting>()

        fun from(key: String): ScaledFloatSetting? =
            ScaledFloatSetting.values().firstOrNull { it.key == key }

        fun clear() = ScaledFloatSetting.values().forEach { it.float = it.defaultValue * it.scale }
    }
}
