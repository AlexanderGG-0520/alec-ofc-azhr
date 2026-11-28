// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

package org.citra.citra_emu.features.settings.ui

import android.content.Context
import android.content.Intent
import android.os.Bundle
import android.text.InputType
import android.view.ViewGroup
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import androidx.activity.OnBackPressedCallback
import androidx.activity.viewModels
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.updatePadding
import androidx.lifecycle.ViewModel
import com.google.android.material.appbar.MaterialToolbar
import com.google.android.material.button.MaterialButton
import com.google.android.material.dialog.MaterialAlertDialogBuilder
import java.util.Locale
import org.citra.citra_emu.R
import org.citra.citra_emu.features.settings.model.GameConfigOption
import org.citra.citra_emu.features.settings.model.GameConfigSchema
import org.citra.citra_emu.features.settings.model.GameConfigTitle
import org.citra.citra_emu.features.settings.model.GameSettingsEditSession
import org.citra.citra_emu.features.settings.utils.SettingsFile
import org.citra.citra_emu.utils.DirectoryInitialization
import org.citra.citra_emu.utils.RefreshRateUtil
import org.citra.citra_emu.utils.ThemeUtil

class GameSettingsViewModel : ViewModel() {
    var session: GameSettingsEditSession? = null
}

/** A title-only editor. No global reset, SystemSaveGame or native reload calls. */
class GameSettingsActivity : AppCompatActivity() {
    private val model: GameSettingsViewModel by viewModels()
    private val session get() = checkNotNull(model.session)
    private val schema = GameConfigSchema
    private lateinit var rows: LinearLayout
    private lateinit var saveButton: MaterialButton
    private val refreshRows = mutableListOf<() -> Unit>()

    override fun onCreate(savedInstanceState: Bundle?) {
        RefreshRateUtil.enforceRefreshRate(this)
        ThemeUtil.setTheme(this)
        super.onCreate(savedInstanceState)

        val id = GameConfigTitle.normalize(intent.getStringExtra(EXTRA_TITLE_ID).orEmpty())
        if (id == null || !DirectoryInitialization.areCitraDirectoriesReady()) {
            loadFailed()
            return
        }
        if (model.session == null) {
            model.session = SettingsFile.openGameEditor(id) { }
        }
        if (model.session?.titleId != id) {
            loadFailed()
            return
        }

        WindowCompat.setDecorFitsSystemWindows(window, false)
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val toolbar = MaterialToolbar(this).apply {
            title = getString(R.string.game_specific_settings)
            subtitle = intent.getStringExtra(EXTRA_TITLE_NAME).orEmpty().ifBlank { id }
        }
        root.addView(toolbar, LinearLayout.LayoutParams(-1, -2))
        setContentView(root)
        setSupportActionBar(toolbar)
        supportActionBar?.setDisplayHomeAsUpEnabled(true)
        ViewCompat.setOnApplyWindowInsetsListener(root) { view, insets ->
            val bars = insets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            view.updatePadding(left = bars.left, top = bars.top, right = bars.right,
                bottom = bars.bottom)
            insets
        }
        ViewCompat.requestApplyInsets(root)

        val scroll = ScrollView(this).apply { isFillViewport = true }
        rows = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(8), dp(16), dp(16))
        }
        scroll.addView(rows, ViewGroup.LayoutParams(-1, -2))
        root.addView(scroll, LinearLayout.LayoutParams(-1, 0, 1f))
        rows.addView(TextView(this).apply {
            text = getString(R.string.game_settings_hint)
            setPadding(0, 0, 0, dp(16))
        })
        numberRow(R.string.cpu_clock_speed, schema.cpuClock, "5", "400",
            { it.toString() }, { it }, { it + "%" })
        choiceRow(R.string.internal_resolution, schema.resolution,
            resources.getStringArray(R.array.resolutionFactorNames).toList(), (0..18).toList())
        booleanRow(R.string.frame_limit_enable, schema.frameLimiter)
        numberRow(R.string.frame_limit_slider, schema.frameLimit, "0", "1000",
            { it.toString() }, { it }, { it + "%" }, decimal = true)
        choiceRow(R.string.texture_filter_name, schema.textureFilter,
            resources.getStringArray(R.array.textureFilterNames).toList(), (0..5).toList())
        choiceRow(R.string.texture_sampling_name, schema.textureSampling,
            resources.getStringArray(R.array.textureSamplingNames).toList(), (0..2).toList())
        booleanRow(R.string.linear_filtering, schema.linearFiltering)
        booleanRow(R.string.use_integer_scaling, schema.integerScaling)
        // Use normalized 0..1 for storage, percentage for display and input.
        numberRow(R.string.audio_volume, schema.volume, "0", "100",
            { (it * 100f).toString() },
            { (it.toDoubleOrNull()?.takeIf { n -> n.isFinite() && n in 0.0..100.0 }
                ?.div(100.0)?.toFloat())?.toString().orEmpty() },
            { it + "%" }, decimal = true)

        rows.addView(MaterialButton(this).apply {
            text = getString(R.string.game_settings_clear)
            setOnClickListener {
                MaterialAlertDialogBuilder(this@GameSettingsActivity)
                    .setTitle(R.string.game_settings_clear)
                    .setMessage(R.string.game_settings_clear_message)
                    .setNegativeButton(android.R.string.cancel, null)
                    .setPositiveButton(android.R.string.ok) { _, _ ->
                        session.clearAll()
                        refresh()
                    }.show()
            }
        }, LinearLayout.LayoutParams(-1, -2))

        saveButton = MaterialButton(this).apply {
            text = getString(R.string.game_settings_save)
            setOnClickListener { save() }
        }
        val params = LinearLayout.LayoutParams(-1, -2).apply {
            setMargins(dp(16), dp(4), dp(16), dp(8))
        }
        root.addView(saveButton, params)
        refresh()
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() = leave()
        })
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density + 0.5f).toInt()

    private fun loadFailed() {
        Toast.makeText(this, R.string.game_settings_load_failed, Toast.LENGTH_LONG).show()
        finish()
    }

    private fun <T : Any> row(
        label: Int, option: GameConfigOption<T>, format: (T) -> String,
        open: () -> Unit
    ) {
        rows.addView(TextView(this).apply {
            setText(label)
            textSize = 16f
            setPadding(0, dp(8), 0, 0)
        })
        val button = MaterialButton(this).apply {
            isAllCaps = false
            setOnClickListener { open() }
        }
        rows.addView(button, LinearLayout.LayoutParams(-1, -2))
        refreshRows.add {
            val value = format(session.get(option))
            button.text = getString(
                if (session.hasOverride(option)) R.string.game_settings_override
                else R.string.game_settings_inherit, value
            )
            button.contentDescription = getString(label) + ": " + button.text
        }
    }

    private fun refresh() {
        refreshRows.forEach { it() }
        saveButton.isEnabled = session.pendingChanges().isNotEmpty()
    }

    private fun <T : Any> choiceRow(
        label: Int, option: GameConfigOption<T>, names: List<String>, values: List<T>
    ) {
        require(names.size == values.size)
        val format: (T) -> String = { value ->
            names.getOrNull(values.indexOf(value)) ?: value.toString()
        }
        row(label, option, format) {
            val choices = listOf(getString(R.string.game_settings_inherit,
                format(session.inherited(option)))) + names
            val selected = if (session.hasOverride(option)) values.indexOf(session.get(option)) + 1 else 0
            MaterialAlertDialogBuilder(this)
                .setTitle(label)
                .setSingleChoiceItems(choices.toTypedArray(), selected) { dialog, which ->
                    if (which == 0) session.clear(option) else session.set(option, values[which - 1])
                    refresh()
                    dialog.dismiss()
                }
                .setNegativeButton(android.R.string.cancel, null)
                .show()
        }
    }

    private fun booleanRow(label: Int, option: GameConfigOption<Boolean>) =
        choiceRow(label, option, listOf(getString(R.string.game_settings_off),
            getString(R.string.game_settings_on)), listOf(false, true))

    private fun <T : Any> numberRow(
        label: Int, option: GameConfigOption<T>, min: String, max: String,
        toInput: (T) -> String, toStored: (String) -> String, display: (String) -> String,
        decimal: Boolean = false
    ) {
        row(label, option, { display(toInput(it)) }) {
            val input = EditText(this).apply {
                inputType = InputType.TYPE_CLASS_NUMBER or
                    (if (decimal) InputType.TYPE_NUMBER_FLAG_DECIMAL else 0)
                setText(toInput(session.get(option)))
                selectAll()
            }
            val container = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(dp(24), dp(8), dp(24), 0)
                addView(input, LinearLayout.LayoutParams(-1, -2))
            }
            val dialog = MaterialAlertDialogBuilder(this)
                .setTitle(label)
                .setMessage(getString(R.string.game_settings_inherit,
                    display(toInput(session.inherited(option)))))
                .setView(container)
                .setNeutralButton(R.string.game_settings_inherit_action) { _, _ ->
                    // Only this row is reset. The full reset is a separate action.
                    session.clear(option)
                    refresh()
                }
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.game_settings_apply, null)
                .create()
            dialog.setOnShowListener {
                dialog.getButton(android.content.DialogInterface.BUTTON_POSITIVE).setOnClickListener {
                    val raw = input.text.toString().trim()
                    val value = option.descriptor.valueFromString(toStored(raw))
                    if (value == null) {
                        input.error = getString(R.string.game_settings_invalid_value, min, max)
                    } else {
                        session.set(option, value)
                        refresh()
                        dialog.dismiss()
                    }
                }
            }
            dialog.show()
        }
    }

    private fun save() {
        if (SettingsFile.saveGameEdits(session) { error ->
                Toast.makeText(this, getString(R.string.error_saving, session.titleId,
                    error.message.orEmpty()), Toast.LENGTH_LONG).show()
            }) {
            Toast.makeText(this, R.string.ini_saved, Toast.LENGTH_SHORT).show()
            finish()
        }
    }

    private fun leave() {
        if (session.pendingChanges().isEmpty()) {
            finish()
            return
        }
        MaterialAlertDialogBuilder(this)
            .setMessage(R.string.game_settings_discard)
            .setNegativeButton(android.R.string.cancel, null)
            .setPositiveButton(R.string.game_settings_discard_action) { _, _ -> finish() }
            .show()
    }

    override fun onSupportNavigateUp(): Boolean {
        leave()
        return true
    }

    companion object {
        private const val EXTRA_TITLE_ID = "title_id"
        private const val EXTRA_TITLE_NAME = "title_name"

        fun launch(context: Context, titleId: Long, titleName: String) {
            if (titleId == 0L) return
            context.startActivity(Intent(context, GameSettingsActivity::class.java).apply {
                putExtra(EXTRA_TITLE_ID, String.format(Locale.ROOT, "%016X", titleId))
                putExtra(EXTRA_TITLE_NAME, titleName)
            })
        }
    }
}
