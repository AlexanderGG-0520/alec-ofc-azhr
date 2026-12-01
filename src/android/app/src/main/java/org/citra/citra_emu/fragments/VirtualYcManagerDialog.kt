// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version

package org.citra.citra_emu.fragments

import android.app.Activity
import android.content.DialogInterface
import android.text.InputFilter
import android.widget.EditText
import android.widget.Toast
import com.google.android.material.dialog.MaterialAlertDialogBuilder
import java.io.File
import java.security.SecureRandom
import org.citra.citra_emu.NativeLibrary
import org.citra.citra_emu.R
import org.citra.citra_emu.utils.BuildUtil

/** Vanilla APK: app-private native paths allow shared AYC atomic writeback. */
object VirtualYcManagerDialog {
    private val random = SecureRandom()

    private fun nativePath(file: File): String = "!" + file.absolutePath

    private fun available(activity: Activity): Boolean =
        !activity.isFinishing && !activity.isDestroyed

    private fun error(activity: Activity, busy: Boolean = false) {
        Toast.makeText(
            activity,
            if (busy) R.string.yc_manager_busy else R.string.yc_manager_error,
            Toast.LENGTH_LONG
        ).show()
    }

    private fun validFile(directory: File, name: String): File? {
        val trimmed = name.trim()
        if (trimmed.isEmpty() || trimmed == "." || trimmed == ".." ||
            trimmed.endsWith(".") || trimmed.toByteArray(Charsets.UTF_8).size > 200 ||
            trimmed.any { it.code < 32 || it in "\\/:*?\"<>|" || Character.isSurrogate(it) }
        ) {
            return null
        }
        val file = File(directory, "$trimmed.ayc")
        return if (file.canonicalFile == file.absoluteFile && !file.exists()) file else null
    }

    fun show(activity: Activity, titleId: Long) {
        if (!available(activity) || BuildUtil.isGooglePlayBuild) return
        val directory = File(activity.filesDir.canonicalFile, "yc-chips")
        if ((!directory.isDirectory && !directory.mkdirs()) ||
            directory.canonicalFile != directory.absoluteFile
        ) {
            error(activity)
            return
        }
        val catalog = NativeLibrary.getVirtualYcCatalog(titleId)
        val names = catalog.associateBy { it.substringBefore(" | ").toInt() }
        val files = directory.listFiles { file ->
            file.isFile && file.extension == "ayc" && file.canonicalFile == file.absoluteFile
        }?.sortedBy { it.name.lowercase() }.orEmpty()
        val inserted = NativeLibrary.getInsertedVirtualYc()
        val labels = files.map { file ->
            val number = NativeLibrary.readVirtualYcAura(nativePath(file))
            val state = when (number) {
                -1 -> activity.getString(R.string.yc_manager_unknown)
                0 -> activity.getString(R.string.yc_manager_empty)
                else -> names[number] ?: "ID $number"
            }
            "${file.nameWithoutExtension} — $state"
        }.toTypedArray()
        val active = when {
            inserted == null -> activity.getString(R.string.yc_manager_busy)
            inserted.isEmpty() -> activity.getString(R.string.yc_manager_none)
            else -> activity.getString(R.string.yc_manager_active, File(inserted).nameWithoutExtension)
        }
        val dialog = MaterialAlertDialogBuilder(activity)
            .setTitle(R.string.yc_manager_title)
            .setItems(arrayOf(active, activity.getString(R.string.yc_manager_notice)) + labels) { _, index ->
                if (index < 2) {
                    show(activity, titleId)
                } else {
                    actions(activity, titleId, directory, files[index - 2])
                }
            }
            .setPositiveButton(R.string.yc_manager_create) { _, _ ->
                chooseAura(activity, titleId, directory, catalog)
            }
            .setNeutralButton(R.string.yc_manager_eject) { _, _ ->
                if (!NativeLibrary.changeVirtualYc(null, true)) error(activity, true)
                show(activity, titleId)
            }
            .setNegativeButton(android.R.string.cancel, null)
            .show()
        dialog.getButton(DialogInterface.BUTTON_NEUTRAL).isEnabled = !inserted.isNullOrEmpty()
    }

    private fun chooseAura(activity: Activity, titleId: Long, directory: File, catalog: Array<String>) {
        if (!available(activity)) return
        MaterialAlertDialogBuilder(activity)
            .setTitle(R.string.yc_manager_search)
            .setItems(catalog) { _, index ->
                val number = catalog[index].substringBefore(" | ").toInt()
                askName(activity, titleId, directory, "") { file ->
                    val uid = ByteArray(6).also { random.nextBytes(it) }
                    NativeLibrary.createVirtualYc(nativePath(file), number, uid)
                }
            }
            .setNegativeButton(android.R.string.cancel) { _, _ -> show(activity, titleId) }
            .show()
    }

    private fun askName(
        activity: Activity,
        titleId: Long,
        directory: File,
        initial: String,
        operation: (File) -> Boolean
    ) {
        if (!available(activity)) return
        val input = EditText(activity).apply {
            setSingleLine()
            filters = arrayOf(InputFilter.LengthFilter(100))
            setText(initial)
        }
        MaterialAlertDialogBuilder(activity)
            .setTitle(R.string.yc_manager_name)
            .setView(input)
            .setPositiveButton(android.R.string.ok) { _, _ ->
                val file = validFile(directory, input.text.toString())
                if (file == null || !operation(file)) error(activity)
                show(activity, titleId)
            }
            .setNegativeButton(android.R.string.cancel) { _, _ -> show(activity, titleId) }
            .show()
    }

    private fun canModify(file: File): Boolean {
        val inserted = NativeLibrary.getInsertedVirtualYc() ?: return false
        return inserted != nativePath(file) && file.isFile && file.canonicalFile == file.absoluteFile
    }

    private fun actions(activity: Activity, titleId: Long, directory: File, file: File) {
        if (!available(activity)) return
        val choices = intArrayOf(
            R.string.yc_manager_insert, R.string.yc_manager_rename,
            R.string.yc_manager_duplicate, R.string.yc_manager_delete
        )
        MaterialAlertDialogBuilder(activity)
            .setTitle(file.nameWithoutExtension)
            .setItems(choices.map { activity.getString(it) }.toTypedArray()) { _, index ->
                when (index) {
                    0 -> {
                        if (!NativeLibrary.changeVirtualYc(nativePath(file), false)) {
                            error(activity, true)
                            show(activity, titleId)
                        }
                    }
                    1 -> askName(activity, titleId, directory, file.nameWithoutExtension) { target ->
                        canModify(file) && !target.exists() && file.renameTo(target)
                    }
                    2 -> askName(activity, titleId, directory, "${file.nameWithoutExtension} (Copy)") { target ->
                        if (!canModify(file)) {
                            false
                        } else {
                            val number = NativeLibrary.readVirtualYcAura(nativePath(file))
                            val uid = ByteArray(6).also { random.nextBytes(it) }
                            number >= 0 && NativeLibrary.createVirtualYc(nativePath(target), number, uid)
                        }
                    }
                    3 -> MaterialAlertDialogBuilder(activity)
                        .setMessage(activity.getString(R.string.yc_manager_confirm_delete, file.nameWithoutExtension))
                        .setPositiveButton(android.R.string.ok) { _, _ ->
                            if (!canModify(file) || !file.delete()) error(activity)
                            show(activity, titleId)
                        }
                        .setNegativeButton(android.R.string.cancel) { _, _ -> show(activity, titleId) }
                        .show()
                }
            }
            .setNegativeButton(android.R.string.cancel) { _, _ -> show(activity, titleId) }
            .show()
    }
}
