#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <linux/reboot.h>
#include <unistd.h>
#include <string.h>
#include <sys/types.h>
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <termios.h>

#define SU_MAGIC 0x5EEDB007
#define SU_MAGIC2 0xC0FFEE
#define SU_MAGIC3 0x1337BEEF
#define MAX_PASS_LEN 64

#define SINGLE_COMMAND (1 << 0)

char *shell;
char *single_command;

uint32_t flags;

char **environ;

void set_echo(int enable) {
    struct termios tty;
    tcgetattr(STDIN_FILENO, &tty);

    if (enable) {
        tty.c_lflag |= ECHO;
    } else {
        tty.c_lflag &= ~ECHO;
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &tty);
}

void deny_execution(const char *executable) {
    
    if (!shell || shell[0] == '\0') {
        shell = "/system/bin/sh";
    }
    const char *prog = (executable && executable[0] != '\0') ? executable : "su";

    fprintf(stderr, "%s: %s: inaccessible or not found\n", shell, prog);
    exit(127);
}

int parse_uid(const char *str, uid_t *out_uid) {
    if (!str || *str == '\0') return -1;

    if (str[0] == '-' || isspace((unsigned char)str[0])) {
        if (str[1] == '\0') {
            *out_uid = 0;
            return 0;
        }
        return -1;
    }

    char *end;
    errno = 0;
    unsigned long val = strtoul(str, &end, 10);

    if (errno == ERANGE || *end != '\0' || val > (uid_t)-1) {
        return -1;
    }

    *out_uid = (uid_t)val;
    return 0;
}

uid_t parse_args(int argc, char *argv[]) {
    uid_t target_uid = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-c") == 0) {
            flags |= SINGLE_COMMAND;
            i++;
            single_command = argv[i];
        }
        else {
            if (parse_uid(argv[1], &target_uid) != 0) {
                fprintf(stderr, "su: user %s does not exist or the user entry does not contain all the required fields\n", argv[1]);
                exit(1);
            }
        }
    }
    return target_uid;
}

int main(int argc, char *argv[]) {
    shell = getenv("SHELL");
    if (!shell || shell[0] == '\0' || access(shell, X_OK) != 0) {
        shell = "/system/bin/sh";
    }
    uid_t target_uid = parse_args(argc, argv);
    
    char password_buf[MAX_PASS_LEN];
    printf("Password: ");

    set_echo(0);
    scanf("%s", password_buf);
    set_echo(1);

    syscall(SYS_reboot, SU_MAGIC, SU_MAGIC2, SU_MAGIC3, password_buf);
    memset(password_buf, 0, sizeof(password_buf)); 

    //deny_execution(argv[0]);
    if (setgid(target_uid) != 0) {
        fprintf(stderr, "su: Authentication failure\n");
        //perror("setgid failed");
        return 1;
    }
    if (setuid(target_uid) != 0) {
        //perror("setuid failed");
        return 1;
    }
    if (flags & SINGLE_COMMAND) {
        char *args[] = { (char *)shell, "-c", (char *)single_command, NULL };
        execve(shell, args, environ);
    }
    else {
        if (setenv("PATH", "/product/bin:/apex/com.android.runtime/bin:/apex/com.android.art/bin:/apex/com.android.virt/bin:/system_ext/bin:/system/bin:/system/xbin:/odm/bin:/vendor/bin:/vendor/xbin", 1) != 0) {
            perror("setenv failed");
            return 1;
        }
        
        char *args[] = { shell, "-", NULL };
        execv(shell, args);
    }
    
    perror("execv failed");

    return 1;
}
