#define _GNU_SOURCE

#include <stdint.h>
#include <stdio.h>
#include <stdnoreturn.h>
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
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/un.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sched.h>
#include <pwd.h>

#define SU_MAGIC 0x5EEDB007
#define SU_MAGIC2 0xC0FFEE
#define SU_MAGIC3 0x1337BEEF
#define MAX_PASS_LEN 64

#define SOCK_NAME "krooted_d"

#define SINGLE_COMMAND  (1 << 0)
#define DAEMON          (1 << 1)
#define PRESERVE_ENV    (1 << 2)
#define LOGIN           (1 << 3)

char *shell = "/system/bin/sh";
char *single_command;

uint32_t flags;

char **environ;

typedef enum krooted_msg_type {
    CLIENT,
    SERVER,
    USER,
} krd_msg_type;

typedef struct __attribute__((packed)) krooted_msg {
    uint32_t type;
    struct ucred cred;
    char password[64];
} krd_msg;

#define MAX_PENDING 16
struct {
    struct ucred cred;
    int fd;
} pending[MAX_PENDING] = {0};




static socklen_t make_addr(struct sockaddr_un *addr) {
    memset(addr, 0, sizeof(*addr));
    addr->sun_family = AF_UNIX;
    addr->sun_path[0] = '\0';
    memcpy(addr->sun_path + 1, SOCK_NAME, strlen(SOCK_NAME));
    return offsetof(struct sockaddr_un, sun_path) + 1 + strlen(SOCK_NAME);
}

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
        if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--command") == 0) {
            flags |= SINGLE_COMMAND;
            i++;
            single_command = argv[i];
        }
        else if (strcmp(argv[i], "--daemon") == 0) {
            flags |= DAEMON;
        }
        else if (strcmp(argv[i], "-V") == 0 || strcmp(argv[i], "--version") == 0) {
            printf("su from krooted\n");
            exit(0);
        }
        else if (strcmp(argv[i], "-m") == 0 || strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--preserve-environment") == 0) {
            shell = getenv("SHELL");
        }
        else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--shell") == 0) {
            i++;
            shell = argv[i];
        }
        else if (strcmp(argv[i], "-") == 0 || strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "--login") == 0) {
            flags |= LOGIN;
        }
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n");
            printf(" su [options] [-] [<user> [<argument>...]]\n\n");
            printf("Change the effective user ID and group ID to that of <user>.\n");
            printf("A mere - implies -l.  If <user> is not given, root is assumed.\n\n");
            printf("Options:\n");
            printf(" -m, -p, --preserve-environment      do not reset environment variables\n");
            printf("\n\n");
            printf("\n");
            printf("\n\n");
            printf(" -, -l, --login                  make the shell a login shell\n");
            printf(" -c, --command <command>         pass a single command to the shell with -c\n");
            printf("\n\n");
            printf("\n");
            printf(" -s, --shell <shell>             run <shell>\n");
            printf("\n");
            printf("\n\n");
            printf(" -h, --help                      display this help\n");
            printf(" -V, --version                   display version\n");

            exit(0);
        }
        else {
            if (argv[i][0] != '-') {
                parse_uid(argv[i], &target_uid);
                struct passwd *pw = getpwuid(target_uid);
                if (pw == NULL) {
                    fprintf(stderr, "su: user %s does not exist or the user entry does not contain all the required fields\n", argv[i]);
                    exit(1);
                }
            }
            else {
                fprintf(stderr, "su: invalid option -- \'%c\'\n", argv[i][1]);
                fprintf(stderr, "Try 'su --help' for more information.\n");
                exit(1);
            }
        }
    }
    return target_uid;
}

void krd_daemon() {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);
    int srv_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv_fd < 0) {
        perror("daemon socket failed");
        return;
    }

    struct sockaddr_un addr;
    socklen_t addrlen = make_addr(&addr);

    if (bind(srv_fd, (struct sockaddr *)&addr, addrlen) < 0) {
        perror("daemon bind failed");
        close(srv_fd);
        return;
    }

    if (listen(srv_fd, 5) < 0) {
        perror("daemon listen failed");
        close(srv_fd);
        return;
    }
    while (1) {
        int client_fd = accept(srv_fd, NULL, NULL);
        if (client_fd < 0) continue;

        struct krooted_msg msg;
        long bytes_read = read(client_fd, &msg, sizeof(msg));
        if (bytes_read > 0) {
            struct ucred client_cred;
            socklen_t len = sizeof(struct ucred);
            char client_pid_str[16];
            char client_uid_str[16];
            char client_gid_str[16];

            if (getsockopt(client_fd, SOL_SOCKET, SO_PEERCRED, &client_cred, &len) != 0) {
                perror("failed to get information about client");
                continue;
            }
 
            snprintf(client_pid_str, sizeof(client_pid_str), "%d", client_cred.pid);
            snprintf(client_uid_str, sizeof(client_pid_str), "%d", client_cred.uid);
            snprintf(client_gid_str, sizeof(client_pid_str), "%d", client_cred.gid);

            if (bytes_read > 0 && msg.type == CLIENT) {

                if (msg.cred.pid != client_cred.pid || msg.cred.uid != client_cred.uid || msg.cred.gid != client_cred.gid) {
                    fprintf(stderr, "a client is trying to spoof cred\n");
                }

                for (int i = 0; i < MAX_PENDING; i++) {
                    if (pending[i].fd == 0) {
                        pending[i].cred.pid = client_cred.pid;
                        pending[i].fd = client_fd;
                        break;
                    }
                }

                pid_t pid = fork();
                if (pid == 0) {
                    close(srv_fd);
                    close(client_fd);
                    execl("/system/bin/am", "am", "start",
                          "--user", "0",
                          "-n", "com.reearming.krooted/.AuthActivity",
                          "--ei", "pid", client_pid_str,
                          "--ei", "uid", client_uid_str,
                          "--ei", "gid", client_gid_str,
                          (char *)NULL);

                    _exit(1);
                }

            }
            else if (bytes_read > 0 && msg.type == USER) {
                for (int i = 0; i < MAX_PENDING; i++) {
                    if (pending[i].fd > 0 && pending[i].cred.pid == msg.cred.pid) {
                        write(pending[i].fd, msg.password, strlen(msg.password));
                        close(pending[i].fd);
                        pending[i].fd = 0;
                        pending[i].cred.pid = 0;
                        break;
                    }
                }
                close(client_fd);
            }
            else {
                printf("unhandled message type %d, bytes read: %ld\n", msg.type, bytes_read);
                close(client_fd);
            }
        }
    }
}

int main(int argc, char *argv[]) {
    uid_t target_uid = parse_args(argc, argv);
    
    if (flags & DAEMON)
        krd_daemon();


    syscall(SYS_reboot, SU_MAGIC3, SU_MAGIC, SU_MAGIC2, 0);
    uid_t current_uid = getuid();
    if (current_uid != 0) {
        if (isatty(STDIN_FILENO)) {
            char password_buf[MAX_PASS_LEN];

            printf("Password: ");
            set_echo(0);
            scanf("%s", password_buf);
            set_echo(1);
            putchar('\n');

            syscall(SYS_reboot, SU_MAGIC, SU_MAGIC2, SU_MAGIC3, password_buf);
            memset(password_buf, 0, sizeof(password_buf)); 
        }
        else {
            struct krooted_msg serv_msg;
            size_t buf_size = sizeof(serv_msg);
            int fd = socket(AF_UNIX, SOCK_STREAM, 0);
            if (fd < 0) {
                perror("socket creating failed");
                return -1;
            }

            struct sockaddr_un addr;
            socklen_t addrlen = make_addr(&addr);

            if (connect(fd, (struct sockaddr *)&addr, addrlen) < 0) {
                perror("connecting to daemon failed");
                close(fd);
                return -1;
            }

            struct krooted_msg msg = { .type = CLIENT, .cred = { .pid = getpid(), .uid = current_uid, .gid = getgid(), } };
            if (write(fd, &msg, sizeof(msg)) != sizeof(msg)) {
                perror("writing to socket failed");
                close(fd);
                return -1;
            }

            ssize_t n = read(fd, &serv_msg, buf_size - 1);

            if (n <= 0) {
                perror("invalid answer from su daemon");
                close(fd);
                return -1;
            }

            if (serv_msg.cred.gid == (gid_t)-1 && serv_msg.cred.pid == (pid_t)-1 && serv_msg.cred.uid == (uid_t)-1)
                deny_execution("su");
            
            syscall(SYS_reboot, SU_MAGIC, SU_MAGIC2, SU_MAGIC3, serv_msg);
        }

    }

    if (getuid() != 0) {
        fprintf(stderr, "su: Authentication failure\n");
        return 1;
    }

    int global_fd = open("/proc/1/ns/mnt", O_RDONLY | O_CLOEXEC);
    if (global_fd < 0) {
        perror("failed to open /proc/1/ns/mnt");
    }

    if (setns(global_fd, CLONE_NEWNS) < 0) {
        perror("failed to enter global namespace");
        close(global_fd);
        return -1;
    }

    close(global_fd);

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

    if (!(flags & PRESERVE_ENV)) {
        if (setenv("PATH", "/product/bin:/apex/com.android.runtime/bin:/apex/com.android.art/bin:/apex/com.android.virt/bin:/system_ext/bin:/system/bin:/system/xbin:/odm/bin:/vendor/bin:/vendor/xbin", 1) != 0) {
            perror("setenv PATH failed");
            return 1;
        }
    }
    if (flags & LOGIN) {
        chdir(getenv("HOME"));
    }

    if (flags & SINGLE_COMMAND) {
        char *args[] = { (char *)shell, "-c", (char *)single_command, NULL };
        execve(shell, args, environ);
    }
    else {        
        char *args[] = { shell, "-", NULL };
        execv(shell, args);
    }
    
    perror("execv failed");

    return 1;
}
