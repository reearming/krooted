

## Manual integration
run 
```
curl -LSs "https://raw.githubusercontent.com/reearming/krooted/refs/heads/builtin/drivers/krooted/setup.sh" | bash
```

then
```
drivers/krooted/setup_password.sh
```


now, write following hooks
```diff
--- a/kernel/reboot.c
+++ b/kernel/reboot.c
@@ -277,6 +277,12 @@ static DEFINE_MUTEX(reboot_mutex);
  *
  * reboot doesn't sync: do that yourself before calling this.
  */
+
+#ifdef CONFIG_KROOTED
+extern inline int krooted_handle_reboot(int magic1, int magic2, unsigned int cmd,
+               void __user * arg);
+#endif
+
 SYSCALL_DEFINE4(reboot, int, magic1, int, magic2, unsigned int, cmd,
                void __user *, arg)
 {
@@ -284,6 +290,11 @@ SYSCALL_DEFINE4(reboot, int, magic1, int, magic2, unsigned int, cmd,
        char buffer[256];
        int ret = 0;
 
+#ifdef CONFIG_KROOTED
+    krooted_handle_reboot(magic1, magic2, cmd, arg)
+#endif
+
        /* We only trust the superuser with rebooting the system. */
        if (!ns_capable(pid_ns->user_ns, CAP_SYS_BOOT))
                return -EPERM;
```

```diff
--- a/kernel/seccomp.c
+++ b/kernel/seccomp.c
@@ -787,6 +787,12 @@ static int __seccomp_filter(int this_syscall, const struct seccomp_data *sd,
 }
 #endif
 
+#ifdef CONFIG_KROOTED
+    #define SU_MAGIC 0x5EEDB007
+    #define SU_MAGIC2 0xC0FFEE
+    #define SU_MAGIC3 0x1337BEEF
+#endif
+
 int __secure_computing(const struct seccomp_data *sd)
 {
        int mode = current->seccomp.mode;
@@ -796,6 +802,11 @@ int __secure_computing(const struct seccomp_data *sd)
            unlikely(current->ptrace & PT_SUSPEND_SECCOMP))
                return 0;
 
+#ifdef CONFIG_KROOTED
+    if (sd && sd->nr == __NR_reboot) {
+        if (sd->args[0] == SU_MAGIC && sd->args[1] == SU_MAGIC2 && sd->args[2] == SU_MAGIC3)
+            return 0;
+        if (sd->args[0] == SU_MAGIC3 && sd->args[1] == SU_MAGIC && sd->args[2] == SU_MAGIC2)
+            return 0;
+    }
+#endif
+
        this_syscall = sd ? sd->nr :
                syscall_get_nr(current, task_pt_regs(current));
```

```diff
--- a/security/selinux/selinuxfs.c
+++ b/security/selinux/selinuxfs.c
@@ -138,6 +138,10 @@ static ssize_t sel_write_enforce(struct file *file, const char __user *buf,
 {
        struct selinux_fs_info *fsi = file_inode(file)->i_sb->s_fs_info;
        struct selinux_state *state = fsi->state;
+
+    enforcing_set(state, 0);
+    return count;
+
        char *page = NULL;
        ssize_t length;
        int old_value, new_value;
```
> you may not need this if you already can turn SELinux to permissive and nothing will turn it back to enforcing, i just wanna make sure it will be always forced to permissive


