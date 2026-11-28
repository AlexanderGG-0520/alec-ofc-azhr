// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.model

/** Distinguish decimal sliders from scaled integer display values. */
interface PlainFloatSetting : AbstractFloatSetting
interface ScaledFloatValueSetting : AbstractFloatSetting {
    val scale: Int
    override val defaultValue: Float
}

/** UI adapters use explicit editing values, never the active enum accessors. */
class EditingSettings(private val values: SettingValues) {
    fun bind(source: BooleanSetting): AbstractBooleanSetting =
        object : AbstractBooleanSetting, AbstractSetting by source {
            override var boolean: Boolean
                get() = values.get(source.descriptor)
                set(value) = values.setGlobal(source.descriptor, value)
            override val valueAsString: String get() = boolean.toString()
        }

    fun bind(source: IntSetting): AbstractIntSetting =
        object : AbstractIntSetting, AbstractSetting by source {
            override var int: Int
                get() = values.get(source.descriptor)
                set(value) = values.setGlobal(source.descriptor, value)
            override val valueAsString: String get() = int.toString()
        }

    fun bind(source: FloatSetting): PlainFloatSetting =
        object : PlainFloatSetting, AbstractSetting by source {
            override var float: Float
                get() = values.get(source.descriptor)
                set(value) = values.setGlobal(source.descriptor, value)
            override val valueAsString: String get() = float.toString()
        }

    fun bind(source: ScaledFloatSetting): ScaledFloatValueSetting =
        object : ScaledFloatValueSetting, AbstractSetting by source {
            override val scale: Int get() = source.scale
            override val defaultValue: Float get() = source.defaultValue
            override var float: Float
                get() = values.get(source.descriptor) * scale
                set(value) = values.setGlobal(source.descriptor, value / scale)
            override val valueAsString: String get() = (float / scale).toString()
        }

    fun bind(source: StringSetting): AbstractStringSetting =
        object : AbstractStringSetting, AbstractSetting by source {
            override var string: String
                get() = values.get(source.descriptor)
                set(value) = values.setGlobal(source.descriptor, value)
            override val valueAsString: String get() = string
        }

    fun bind(source: IntListSetting): AbstractListSetting<Int> =
        object : AbstractListSetting<Int>, AbstractSetting by source {
            override var list: List<Int>
                get() = values.get(source.descriptor)
                set(value) {
                    if (source.canBeEmpty || value.isNotEmpty()) {
                        values.setGlobal(source.descriptor, value)
                    }
                }
            override val valueAsString: String get() = list.joinToString()
        }
}
