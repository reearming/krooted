package com.reearming.krooted

import android.app.Activity
import android.app.AlertDialog
import android.net.LocalSocket
import android.net.LocalSocketAddress
import android.os.Bundle
import android.text.InputType
import android.widget.EditText
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.concurrent.thread
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build

class AuthActivity : Activity() {

    fun resolveCallerName(context: Context, uid: Int): String {

        val pm = context.packageManager

        if (uid == 0) return "root"
        if (uid == 1000) return "Android System"
        if (uid == 2000) return "Shell"

        val packages = pm.getPackagesForUid(uid)
        if (packages.isNullOrEmpty()) {
            return pm.getNameForUid(uid) ?: "Unknown"
        }

        val appNames = packages.mapNotNull { pkg ->
            try {
                val info = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    pm.getApplicationInfo(pkg, PackageManager.ApplicationInfoFlags.of(0))
                } else {
                    @Suppress("DEPRECATION")
                    pm.getApplicationInfo(pkg, 0)
                }
                "${pm.getApplicationLabel(info)} ($pkg)"
            } catch (e: PackageManager.NameNotFoundException) {
                pkg
            }
        }

        return appNames.joinToString(", ")
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val targetPid = intent.getIntExtra("pid", -1)
        val targetUid = intent.getIntExtra("uid", -1)
        val targetGid = intent.getIntExtra("gid", -1)

        val appName = resolveCallerName(this, targetUid)

        if (targetPid == -1) {
            finish()
            return
        }

        val input = EditText(this).apply {
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
            hint = "krooted password"
        }

        AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle("krooted root request")
            .setMessage("PID: $targetPid, UID: $targetUid, GID: $targetGid\n$appName")
            .setView(input)
            .setCancelable(true)
            .setPositiveButton("accept") { _, _ ->
                val password = input.text.toString()
                sendPasswordToDaemon(targetPid, targetUid, targetGid, password)
            }
            .setNegativeButton("decline") { _, _ ->
                val password = input.text.toString()
                sendPasswordToDaemon(-1, -1, -1, "")
            }
            .setOnCancelListener {
                finish()
            }
            .show()
    }

    private fun sendPasswordToDaemon(pid: Int, uid: Int, gid: Int, password: String) {
        thread {
            try {
                LocalSocket().use { socket ->
                    socket.connect(
                        LocalSocketAddress("krooted_d", LocalSocketAddress.Namespace.ABSTRACT)
                    )
                    //64 for password + 4 for gid + 4 for uid + 4 + pid + 4 for type
                    val buffer = ByteBuffer.allocate(64 + 4 + 4 + 4 + 4).order(ByteOrder.LITTLE_ENDIAN)
                    buffer.putInt(2)
                    buffer.putInt(pid)
                    buffer.putInt(uid);
                    buffer.putInt(gid);

                    val pwdBytes = password.toByteArray(Charsets.UTF_8)
                    val len = minOf(pwdBytes.size, 63)
                    buffer.put(pwdBytes, 0, len)

                    socket.outputStream.write(buffer.array())
                    socket.outputStream.flush()
                }
            } catch (e: Exception) {
                e.printStackTrace()
            } finally {
                runOnUiThread { finish() }
            }
        }
    }
}
