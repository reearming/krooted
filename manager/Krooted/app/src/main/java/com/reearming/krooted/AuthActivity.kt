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

class AuthActivity : Activity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val targetPid = intent.getIntExtra("pid", -1)
        if (targetPid == -1) {
            finish()
            return
        }

        val input = EditText(this).apply {
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
            hint = "krooted password"
        }

        AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle("krooted")
            .setMessage("root request (PID: $targetPid)")
            .setView(input)
            .setCancelable(true)
            .setPositiveButton("accept") { _, _ ->
                val pwd = input.text.toString()
                sendPasswordToDaemon(targetPid, pwd)
            }
            .setNegativeButton("decline") { _, _ ->
                finish()
            }
            .setOnCancelListener {
                finish()
            }
            .show()
    }

    private fun sendPasswordToDaemon(pid: Int, password: String) {
        thread {
            try {
                LocalSocket().use { socket ->
                    socket.connect(
                        LocalSocketAddress("krooted_d", LocalSocketAddress.Namespace.ABSTRACT)
                    )

                    val buffer = ByteBuffer.allocate(72).order(ByteOrder.LITTLE_ENDIAN)
                    buffer.putInt(2)
                    buffer.putInt(pid)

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
