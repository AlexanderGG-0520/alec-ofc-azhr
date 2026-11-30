// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version

package org.citra.citra_emu.fragments

import android.app.Dialog
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.Settings
import androidx.appcompat.app.AlertDialog
import androidx.core.content.FileProvider
import androidx.fragment.app.DialogFragment
import androidx.lifecycle.lifecycleScope
import com.google.android.material.dialog.MaterialAlertDialogBuilder
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.citra.citra_emu.R
import org.citra.citra_emu.features.updatechecker.UpdateChecker
import org.citra.citra_emu.utils.BuildUtil
import org.citra.citra_emu.utils.Log

class UpdateAvailableNotificationFragment : DialogFragment() {
    private val newVersion: String
        get() = requireArguments().getString(ARG_VERSION).orEmpty()

    override fun onCreateDialog(savedInstanceState: Bundle?): Dialog {
        BuildUtil.assertNotGooglePlay()
        return MaterialAlertDialogBuilder(requireContext())
            .setTitle(R.string.update_available)
            .setMessage(getString(R.string.update_available_description, newVersion))
            .setPositiveButton(R.string.yw_update_install, null)
            .setNeutralButton(R.string.yw_update_release_page) { _, _ ->
                startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(
                    "https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases/tag/$newVersion"
                )))
            }
            .setNegativeButton(android.R.string.cancel, null)
            .create()
    }

    override fun onStart() {
        super.onStart()
        val alert = requireDialog() as AlertDialog
        val install = alert.getButton(AlertDialog.BUTTON_POSITIVE)
        install.setOnClickListener {
            val appContext = requireContext().applicationContext
            if (!appContext.packageManager.canRequestPackageInstalls()) {
                alert.setMessage(getString(R.string.yw_update_permission))
                startActivity(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:${appContext.packageName}")))
                return@setOnClickListener
            }
            val tag = newVersion
            install.isEnabled = false
            alert.getButton(AlertDialog.BUTTON_NEUTRAL).isEnabled = false
            alert.setMessage(getString(R.string.yw_update_downloading))
            lifecycleScope.launch {
                try {
                    val apk = withContext(Dispatchers.IO) { UpdateChecker.downloadApk(appContext, tag) }
                    if (!isAdded || dialog?.isShowing != true) return@launch
                    val uri = FileProvider.getUriForFile(appContext, "${appContext.packageName}.ywupdates", apk)
                    startActivity(Intent(Intent.ACTION_VIEW).apply {
                        setDataAndType(uri, "application/vnd.android.package-archive")
                        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                    })
                    dismiss()
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Exception) {
                    Log.error("[UpdateChecker] APK update failed: $e")
                    if (isAdded && dialog?.isShowing == true) {
                        alert.setMessage(getString(R.string.yw_update_failed))
                        install.isEnabled = true
                        alert.getButton(AlertDialog.BUTTON_NEUTRAL).isEnabled = true
                    }
                }
            }
        }
    }

    companion object {
        const val TAG = "UpdateAvailableNotificationFragment"
        private const val ARG_VERSION = "version"

        fun newInstance(newVersion: String): UpdateAvailableNotificationFragment {
            BuildUtil.assertNotGooglePlay()
            return UpdateAvailableNotificationFragment().apply {
                arguments = Bundle().apply { putString(ARG_VERSION, newVersion) }
            }
        }
    }
}
