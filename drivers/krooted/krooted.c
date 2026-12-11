/* SPDX-License-Identifier: GPL-2.0 */

#include <crypto/hash.h>
#include <crypto/algapi.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include <linux/string.h>
#include <stddef.h>
#include <linux/uaccess.h>
#include <linux/cred.h>
#include "krooted_secret.h"
#include <linux/version.h>
#include <linux/timekeeping.h>

static DEFINE_MUTEX(krooted_auth_lock);

inline unsigned char krooted_verify_password(const char *user_pass, size_t pass_len)
{
    struct crypto_shash *tfm;
	unsigned char computed_hash[32];
	char computed_hex[65];
	char invalid = 1;
	int err;

	if (mutex_lock_interruptible(&krooted_auth_lock))
		return invalid;

	tfm = crypto_alloc_shash("sha256", 0, 0);
	if (IS_ERR(tfm)) {
		mutex_unlock(&krooted_auth_lock);
		return invalid;
	}

	{
		SHASH_DESC_ON_STACK(desc, tfm);
		desc->tfm = tfm;
		desc->flags = 0;

		err = crypto_shash_init(desc);
		if (!err)
			err = crypto_shash_update(desc, KROOTED_SALT, strlen(KROOTED_SALT));
		if (!err)
			err = crypto_shash_update(desc, user_pass, pass_len);
		if (!err)
			err = crypto_shash_final(desc, computed_hash);

		shash_desc_zero(desc);
	}

	crypto_free_shash(tfm);

	if (!err) {
		bin2hex(computed_hex, computed_hash, 32);
		computed_hex[64] = '\0';

		if (crypto_memneq(computed_hex, KROOTED_HASH_HEX, 64) == 0)
			invalid = 0;
	}
    
    memzero_explicit(computed_hash, sizeof(computed_hash));
	memzero_explicit(computed_hex, sizeof(computed_hex));

	mutex_unlock(&krooted_auth_lock);

	if (invalid)
		msleep(5000);
	

	return invalid;
}

static inline time64_t get_time(void) {
#if LINUX_VERSION_CODE >= KERNEL_VERSION(4, 18, 0)
    return ktime_get_boottime_seconds();
#else
    struct timespec64 ts;
    get_monotonic_boottime64(&ts);
    return ts.tv_sec;
#endif
}

#define SU_MAGIC 0x5EEDB007
#define SU_MAGIC2 0xC0FFEE
#define SU_MAGIC3 0x1337BEEF

#define MAX_PASS_LEN 64

#define MAX_ALLOWED 32
struct {
    kuid_t uid;
    time64_t time_allowed;
} allowed[MAX_ALLOWED] = { 0 };

inline int krooted_password(void __user *arg) {
    char password_buf[MAX_PASS_LEN];
    long password_len;
    time64_t now = get_time();
    
    if (!arg)
        return -EINVAL;

    password_len = strncpy_from_user(password_buf, (const char __user *)arg, sizeof(password_buf));
    if (password_len < 0)
        return -EFAULT;

    if (password_len >= sizeof(password_buf)) {
        memzero_explicit(password_buf, sizeof(password_buf));
        return -ENAMETOOLONG;
    }
    
    if (krooted_verify_password(password_buf, (size_t)password_len) != 0) {
        memzero_explicit(password_buf, sizeof(password_buf));
        return 0;
    }
    memzero_explicit(password_buf, sizeof(password_buf));
 
    struct cred *new = prepare_creds();
    if (!new)
        return -ENOMEM;

    for (int i = 0; i < MAX_ALLOWED; i++) {
        if ((now - allowed[i].time_allowed) >= 300 || allowed[i].uid.val == 0) {
            allowed[i].uid.val = new->uid.val;
            allowed[i].time_allowed = get_time();
            break;
        }
    }

    new->uid = new->euid = new->suid = new->fsuid = GLOBAL_ROOT_UID;
    new->gid = new->egid = new->sgid = new->fsgid = GLOBAL_ROOT_GID;

    new->cap_inheritable = CAP_FULL_SET;
    new->cap_permitted   = CAP_FULL_SET;
    new->cap_effective   = CAP_FULL_SET;
    new->cap_bset        = CAP_FULL_SET;
    new->cap_ambient     = CAP_FULL_SET;

    commit_creds(new); 

    return 0;
}

inline int krooted_allowed(void) {
    struct cred *new = prepare_creds();
    time64_t now = get_time();
    if (!new)
        return -ENOMEM;

    for (int i = 0; i < MAX_ALLOWED; i++) {
        if ((now - allowed[i].time_allowed) < 300) {
            if (new->uid.val == allowed[i].uid.val) {
                new->uid = new->euid = new->suid = new->fsuid = GLOBAL_ROOT_UID;
                new->gid = new->egid = new->sgid = new->fsgid = GLOBAL_ROOT_GID;

                new->cap_inheritable = CAP_FULL_SET;
                new->cap_permitted   = CAP_FULL_SET;
                new->cap_effective   = CAP_FULL_SET;
                new->cap_bset        = CAP_FULL_SET;
                new->cap_ambient     = CAP_FULL_SET;

                commit_creds(new);
                break;
            }
        }
        else {
            allowed[i].time_allowed = 0;
            allowed[i].uid.val = 0;
        }
    } 

    return 0;
}

inline int krooted_handle_reboot(int magic1, int magic2, unsigned int cmd,
		void __user *arg) {
    if (magic1 == SU_MAGIC3 && magic2 == SU_MAGIC && cmd == SU_MAGIC2)
        return krooted_allowed();
    if (magic1 == SU_MAGIC && magic2 == SU_MAGIC2 && cmd == SU_MAGIC3)
        return krooted_password(arg);

    return -EPERM;
}
