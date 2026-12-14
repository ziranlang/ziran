/* Real kernel operations issued by a C99 -> ZX program in a temporary working
   directory. Every CHECK names a pinned syscall. Neither unavailable syscalls
   nor rejected argument probes count as successful behavior coverage. */
#include <ziran_linux.h>
#include <zx.h>

#define RUN0(name) zx_linux_syscall(zx(name), zxv_array())
#define RUN(name, ...) zx_linux_syscall(zx(name), zx_list(__VA_ARGS__))
#define CHECK(name, condition) record(name, (condition), #condition)

static double value(zx_value result) {
  return zxv_as_number(zx_get(result, "value"));
}

static int error(zx_value result) {
  return (int)zxv_as_number(zx_get(result, "error"));
}

static int success(zx_value result) {
  return error(result) == 0 && value(result) >= 0;
}

static void record(const char *name, int passed, const char *detail) {
  zxv_print(zxv_json_stringify(zx_props("name", zxv_string(name), "passed", passed,
                                        "detail", zxv_string(detail))));
}

static zx_value bytes(int length) {
  return zxv_new_bytes(zx(length));
}

static unsigned int word(zx_value buffer, int offset) {
  unsigned int result = 0;
  for (int i = 3; i >= 0; i--) {
    result = (result << 8) | (unsigned int)zxv_as_number(zx_get(buffer, offset + i));
  }
  return result;
}

static void put(zx_value buffer, int offset, unsigned int n) {
  for (int i = 0; i < 4; i++) {
    zx_set(buffer, offset + i, n & 255);
    n >>= 8;
  }
}

static zx_value pointer(zx_value buffer, int offset) {
  return zx_props("buffer", buffer, "offset", offset);
}

static void identity(void) {
  zx_value abi = zx_linux_abi();
  CHECK("uname", zxv_equal(zx_get(abi, "architecture"), zx("x86_64")) &&
                     zxv_as_number(zx_get(abi, "pointerBytes")) == 8 &&
                     zxv_equal(zx_get(abi, "byteOrder"), zx("little")));
  int pid = value(RUN0("getpid"));
  CHECK("getpid", pid > 0);
  CHECK("getppid", value(RUN0("getppid")) > 0);
  CHECK("gettid", value(RUN0("gettid")) == pid);
  CHECK("getuid", success(RUN0("getuid")));
  CHECK("geteuid", success(RUN0("geteuid")));
  CHECK("getgid", success(RUN0("getgid")));
  CHECK("getegid", success(RUN0("getegid")));
  CHECK("getpgrp", value(RUN0("getpgrp")) > 0);
  CHECK("getpgid", value(RUN("getpgid", 0)) == value(RUN0("getpgrp")));
  CHECK("getsid", value(RUN("getsid", 0)) > 0);
  zx_value ids = bytes(12);
  CHECK("getresuid", success(RUN("getresuid", ids, pointer(ids, 4), pointer(ids, 8))) &&
                         word(ids, 0) == value(RUN0("getuid")) &&
                         word(ids, 4) == value(RUN0("geteuid")));
  CHECK("getresgid", success(RUN("getresgid", ids, pointer(ids, 4), pointer(ids, 8))) &&
                         word(ids, 0) == value(RUN0("getgid")) &&
                         word(ids, 4) == value(RUN0("getegid")));
  int groups = value(RUN("getgroups", 0, 0));
  CHECK("getgroups",
        groups >= 0 && value(RUN("getgroups", groups, bytes(groups * 4))) == groups);
  zx_value name = bytes(390);
  CHECK("uname", success(RUN("uname", name)) && word(name, 0) == 0x756e694c);
  CHECK("sysinfo", success(RUN("sysinfo", bytes(112))));
  CHECK("times", success(RUN("times", bytes(32))));
  CHECK("getrusage", success(RUN("getrusage", 0, bytes(144))));
  zx_value limit = bytes(16);
  CHECK("getrlimit", success(RUN("getrlimit", 7, limit)) && word(limit, 0) > 0);
  CHECK("setrlimit", success(RUN("setrlimit", 7, limit)));
  CHECK("prlimit64", success(RUN("prlimit64", 0, 7, 0, limit)) && word(limit, 0) > 0);
  int mask = value(RUN("umask", 63));
  CHECK("umask", value(RUN("umask", mask)) == 63);
  CHECK("sched_yield", success(RUN0("sched_yield")));
  int scheduler = value(RUN("sched_getscheduler", 0));
  CHECK("sched_getscheduler", scheduler >= 0);
  zx_value param = bytes(4);
  CHECK("sched_getparam", success(RUN("sched_getparam", 0, param)));
  CHECK("sched_setparam", success(RUN("sched_setparam", 0, param)));
  CHECK("sched_setscheduler", success(RUN("sched_setscheduler", 0, scheduler, param)));
  CHECK("sched_get_priority_min", value(RUN("sched_get_priority_min", 1)) == 1);
  CHECK("sched_get_priority_max", value(RUN("sched_get_priority_max", 1)) == 99);
  zx_value affinity = bytes(1024);
  int size = value(RUN("sched_getaffinity", 0, 1024, affinity));
  CHECK("sched_getaffinity", size > 0 && size <= 1024);
  CHECK("sched_setaffinity", success(RUN("sched_setaffinity", 0, size, affinity)));
  CHECK("getcpu", success(RUN("getcpu", bytes(4), bytes(4), 0)));
  int priority = value(RUN("getpriority", 0, 0));
  CHECK("getpriority", priority >= 1 && priority <= 40);
  CHECK("setpriority", success(RUN("setpriority", 0, 0, 20 - priority)));
  zx_value process_name = bytes(16);
  CHECK("prctl", success(RUN("prctl", 16, process_name)) && word(process_name, 0) != 0);
  CHECK("personality", success(RUN("personality", 0xffffffffU)));
}

static void clocks(void) {
  zx_value now = bytes(16), later = bytes(16), zero = bytes(16);
  CHECK("clock_gettime", success(RUN("clock_gettime", 1, now)) && word(now, 0) > 0);
  CHECK("clock_getres", success(RUN("clock_getres", 1, later)) && word(later, 8) > 0);
  CHECK("gettimeofday",
        success(RUN("gettimeofday", later, 0)) && word(later, 0) > 1700000000);
  zx_value seconds = bytes(8);
  zx_value result = RUN("time", seconds);
  CHECK("time", success(result) && value(result) == word(seconds, 0));
  CHECK("nanosleep", success(RUN("nanosleep", zero, later)));
  CHECK("clock_nanosleep", success(RUN("clock_nanosleep", 1, 0, zero, later)));
  CHECK("getitimer", success(RUN("getitimer", 0, bytes(32))));
  CHECK("setitimer", success(RUN("setitimer", 0, bytes(32), bytes(32))));
  CHECK("alarm", value(RUN("alarm", 0)) == 0);
  CHECK("getrandom", value(RUN("getrandom", bytes(32), 32, 0)) == 32);
  int timer = value(RUN("timerfd_create", 1, 0));
  CHECK("timerfd_create", timer >= 0);
  zx_value setting = bytes(32);
  put(setting, 24, 1);
  CHECK("timerfd_settime",
        success(RUN("timerfd_settime", timer, 0, setting, bytes(32))));
  CHECK("read", value(RUN("read", timer, bytes(8), 8)) == 8);
  CHECK("timerfd_gettime", success(RUN("timerfd_gettime", timer, bytes(32))));
  RUN("close", timer);
  /* modes == 0 queries clock discipline without changing the host clock. */
  CHECK("adjtimex", success(RUN("adjtimex", bytes(208))));
  CHECK("clock_adjtime", success(RUN("clock_adjtime", 0, bytes(208))));
}

static void credentials(void) {
  int uid = value(RUN0("getuid")), gid = value(RUN0("getgid"));
  int euid = value(RUN0("geteuid")), egid = value(RUN0("getegid"));
  CHECK("setuid", success(RUN("setuid", uid)) && value(RUN0("getuid")) == uid);
  CHECK("setgid", success(RUN("setgid", gid)) && value(RUN0("getgid")) == gid);
  CHECK("setreuid", success(RUN("setreuid", uid, euid)));
  CHECK("setregid", success(RUN("setregid", gid, egid)));
  zx_value ids = bytes(12);
  RUN("getresuid", ids, pointer(ids, 4), pointer(ids, 8));
  CHECK("setresuid",
        success(RUN("setresuid", word(ids, 0), word(ids, 4), word(ids, 8))));
  RUN("getresgid", ids, pointer(ids, 4), pointer(ids, 8));
  CHECK("setresgid",
        success(RUN("setresgid", word(ids, 0), word(ids, 4), word(ids, 8))));
  int filesystem_uid = value(RUN("setfsuid", -1));
  int filesystem_gid = value(RUN("setfsgid", -1));
  CHECK("setfsuid", value(RUN("setfsuid", filesystem_uid)) == filesystem_uid);
  CHECK("setfsgid", value(RUN("setfsgid", filesystem_gid)) == filesystem_gid);
  zx_value header = bytes(8), capabilities = bytes(24);
  put(header, 0, 0x20080522);
  CHECK("capget", success(RUN("capget", header, capabilities)));
  CHECK("capset", success(RUN("capset", header, capabilities)));
  zx_value attributes = bytes(56);
  CHECK("sched_getattr", success(RUN("sched_getattr", 0, attributes, 56, 0)) &&
                             word(attributes, 0) >= 48);
  CHECK("sched_setattr", success(RUN("sched_setattr", 0, attributes, 0)));
  CHECK("sched_rr_get_interval", success(RUN("sched_rr_get_interval", 0, bytes(16))));
  int io_priority = value(RUN("ioprio_get", 1, 0));
  CHECK("ioprio_get", io_priority >= 0);
  CHECK("ioprio_set", success(RUN("ioprio_set", 1, 0, io_priority)));
  zx_value robust = bytes(8), length = bytes(8);
  CHECK("get_robust_list",
        success(RUN("get_robust_list", 0, robust, length)) && word(length, 0) == 24);
  CHECK("sigaltstack", success(RUN("sigaltstack", 0, bytes(24))));
  zx_value action = bytes(4);
  put(action, 0, 0x7fff0000);
  CHECK("seccomp", success(RUN("seccomp", 2, 0, action)));
}

static void processes(void) {
  zx_value pipe = bytes(8), markers = bytes(8), status = bytes(4);
  RUN("pipe", pipe);
  int reader = word(pipe, 0), writer = word(pipe, 4);
  int child = value(RUN0("fork"));
  if (child == 0) {
    int pid = value(RUN0("getpid"));
    put(markers, 0, success(RUN("setpgid", 0, 0)) && value(RUN0("getpgrp")) == pid);
    put(markers, 4, value(RUN("set_tid_address", bytes(4))) == pid);
    RUN("write", writer, markers, 8);
    RUN("exit", 37);
  }
  CHECK("fork", child > 0);
  int got = child > 0 ? value(RUN("read", reader, markers, 8)) : 0;
  CHECK("setpgid", got == 8 && word(markers, 0) == 1);
  CHECK("set_tid_address", got == 8 && word(markers, 4) == 1);
  CHECK("wait4", value(RUN("wait4", child, status, 0, bytes(144))) == child);
  CHECK("exit", word(status, 0) == (37 << 8));
  child = value(RUN0("fork"));
  if (child == 0) {
    put(markers, 0, value(RUN0("setsid")) == value(RUN0("getpid")));
    RUN("write", writer, markers, 4);
    RUN("exit_group", 39);
  }
  got = child > 0 ? value(RUN("read", reader, markers, 4)) : 0;
  CHECK("setsid", child > 0 && got == 4 && word(markers, 0) == 1);
  zx_value info = bytes(128);
  CHECK("waitid", success(RUN("waitid", 1, child, info, 4, 0)) &&
                      word(info, 16) == child && word(info, 8) == 1);
  CHECK("exit_group", word(info, 24) == 39);
  RUN("close", reader);
  RUN("close", writer);
  /* A zero-stack clone without CLONE_VM has fork's independent memory model. */
  child = value(RUN("clone", 17, 0, 0, 0, 0));
  if (child == 0) {
    RUN("exit_group", 41);
  }
  CHECK("clone", child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
                     word(status, 0) == (41 << 8));
  zx_value clone_arguments = bytes(88);
  put(clone_arguments, 32, 17);
  child = value(RUN("clone3", clone_arguments, 88));
  if (child == 0) {
    RUN("exit_group", 42);
  }
  CHECK("clone3", child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
                      word(status, 0) == (42 << 8));
  zx_value argv =
      zx_props("buffer", bytes(16), "pointers", zx_list(zx_list(0, zx("true"))));
  zx_value environment = bytes(8);
  child = value(RUN0("fork"));
  if (child == 0) {
    RUN("execve", "/usr/bin/true", argv, environment);
    RUN("exit_group", 99);
  }
  CHECK("execve", child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
                      word(status, 0) == 0);
  int executable = value(RUN("open", "/usr/bin/true", 0));
  child = value(RUN0("fork"));
  if (child == 0) {
    RUN("execveat", executable, "", argv, environment, 4096);
    RUN("exit_group", 99);
  }
  CHECK("execveat", executable >= 0 && child > 0 &&
                        value(RUN("wait4", child, status, 0, 0)) == child &&
                        word(status, 0) == 0);
  RUN("close", executable);
  int descriptor = value(RUN("open", "close-range", 578, 384));
  int reserved = value(RUN("fcntl", descriptor, 1030, 512));
  CHECK("close_range", reserved >= 512 &&
                           success(RUN("close_range", reserved, reserved, 0)) &&
                           error(RUN("fcntl", reserved, 1)) == 9);
  RUN("close", descriptor);
}

static void ipc(void) {
  int semaphore = value(RUN("semget", 0, 1, 512 | 384));
  CHECK("semget", semaphore >= 0);
  CHECK("semctl", success(RUN("semctl", semaphore, 0, 16, 7)) &&
                      value(RUN("semctl", semaphore, 0, 12, 0)) == 7);
  zx_value operation = bytes(6);
  put(operation, 2, 65535);
  CHECK("semop", success(RUN("semop", semaphore, operation, 1)) &&
                     value(RUN("semctl", semaphore, 0, 12, 0)) == 6);
  CHECK("semtimedop", success(RUN("semtimedop", semaphore, operation, 1, bytes(16))) &&
                          value(RUN("semctl", semaphore, 0, 12, 0)) == 5);
  RUN("semctl", semaphore, 0, 0, 0);
  int queue = value(RUN("msgget", 0, 512 | 384));
  CHECK("msgget", queue >= 0);
  zx_value message = bytes(16), received = bytes(16);
  put(message, 0, 1);
  put(message, 8, 0x585a);
  CHECK("msgsnd", success(RUN("msgsnd", queue, message, 2, 0)));
  CHECK("msgrcv", value(RUN("msgrcv", queue, received, 8, 0, 2048)) == 2 &&
                      word(received, 0) == 1 && word(received, 8) == 0x585a);
  zx_value metadata = bytes(256);
  CHECK("msgctl", success(RUN("msgctl", queue, 2, metadata)) &&
                      word(metadata, 80) == 0 && word(metadata, 88) >= 2);
  RUN("msgctl", queue, 0, 0);
  int shared = value(RUN("shmget", 0, 4096, 512 | 384));
  CHECK("shmget", shared >= 0);
  zx_value mapping = RUN("shmat", shared, 0, 0);
  CHECK("shmat", success(mapping));
  CHECK("shmctl",
        success(RUN("shmctl", shared, 2, metadata)) && word(metadata, 48) == 4096);
  CHECK("shmdt", success(RUN("shmdt", zx_list(zx_get(mapping, "low"),
                                              zx_get(mapping, "high")))));
  RUN("shmctl", shared, 0, 0);
  /* Kernel mqueue names omit the leading slash used by libc mq_open. */
  zx_value name =
      zxv_concat(zx("ziran-coverage-"), zxv_to_string(zx_get(RUN0("getpid"), "value")));
  zx_value attr = bytes(64);
  put(attr, 8, 4);
  put(attr, 16, 16);
  int mailbox = value(RUN("mq_open", name, 524482, 384, attr));
  CHECK("mq_open", mailbox >= 0);
  /* Unlink immediately so even a later failure leaves no named queue behind. */
  CHECK("mq_unlink", success(RUN("mq_unlink", name)));
  CHECK("mq_getsetattr", success(RUN("mq_getsetattr", mailbox, 0, attr)) &&
                             word(attr, 8) == 4 && word(attr, 16) == 16);
  CHECK("mq_timedsend", success(RUN("mq_timedsend", mailbox, "ZX", 2, 3, 0)));
  zx_value priority = bytes(4);
  CHECK("mq_timedreceive",
        value(RUN("mq_timedreceive", mailbox, received, 16, priority, 0)) == 2 &&
            word(received, 0) % 65536 == 0x585a && word(priority, 0) == 3);
  zx_value notification = bytes(64);
  put(notification, 12, 1);
  CHECK("mq_notify", success(RUN("mq_notify", mailbox, notification)) &&
                         success(RUN("mq_notify", mailbox, 0)));
  RUN("close", mailbox);
}

static void files(void) {
  const char *path = "file";
  int fd = value(RUN("open", path, 578, 384));
  CHECK("open", fd >= 0);
  CHECK("write", value(RUN("write", fd, "hello", 5)) == 5);
  CHECK("lseek", value(RUN("lseek", fd, 0, 0)) == 0);
  zx_value data = bytes(16);
  CHECK("read", value(RUN("read", fd, data, 5)) == 5 && word(data, 0) == 0x6c6c6568);
  CHECK("pread64",
        value(RUN("pread64", fd, data, 2, 1)) == 2 && word(data, 0) % 65536 == 0x6c65);
  CHECK("pwrite64", value(RUN("pwrite64", fd, "H", 1, 0)) == 1 &&
                        value(RUN("pread64", fd, data, 1, 0)) == 1 &&
                        word(data, 0) % 256 == 72);
  CHECK("fstat", success(RUN("fstat", fd, bytes(144))));
  CHECK("stat", success(RUN("stat", path, bytes(144))));
  CHECK("lstat", success(RUN("lstat", path, bytes(144))));
  CHECK("newfstatat", success(RUN("newfstatat", -100, path, bytes(144), 0)));
  CHECK("access", success(RUN("access", path, 6)));
  CHECK("faccessat", success(RUN("faccessat", -100, path, 6)));
  CHECK("faccessat2", success(RUN("faccessat2", -100, path, 6, 0)));
  CHECK("statfs", success(RUN("statfs", ".", bytes(120))));
  CHECK("fstatfs", success(RUN("fstatfs", fd, bytes(120))));
  CHECK("chmod", success(RUN("chmod", path, 384)));
  CHECK("fchmod", success(RUN("fchmod", fd, 384)));
  CHECK("fchmodat", success(RUN("fchmodat", -100, path, 384)));
  CHECK("fchmodat2", success(RUN("fchmodat2", -100, path, 384, 0)));
  CHECK("chown", success(RUN("chown", path, -1, -1)));
  CHECK("lchown", success(RUN("lchown", path, -1, -1)));
  CHECK("fchown", success(RUN("fchown", fd, -1, -1)));
  CHECK("fchownat", success(RUN("fchownat", -100, path, -1, -1, 0)));
  CHECK("fsync", success(RUN("fsync", fd)));
  CHECK("fdatasync", success(RUN("fdatasync", fd)));
  CHECK("sync_file_range", success(RUN("sync_file_range", fd, 0, 5, 7)));
  CHECK("ftruncate",
        success(RUN("ftruncate", fd, 3)) && value(RUN("lseek", fd, 0, 2)) == 3);
  CHECK("truncate",
        success(RUN("truncate", path, 9)) && value(RUN("lseek", fd, 0, 2)) == 9);
  CHECK("fallocate", success(RUN("fallocate", fd, 0, 0, 4096)) &&
                         value(RUN("lseek", fd, 0, 2)) == 4096);
  CHECK("fadvise64", success(RUN("fadvise64", fd, 0, 0, 0)));
  CHECK("readahead", success(RUN("readahead", fd, 0, 4096)));
  CHECK("fcntl", success(RUN("fcntl", fd, 1)));
  int copy = value(RUN("dup", fd));
  CHECK("dup", copy >= 0 && value(RUN("lseek", copy, 0, 2)) == 4096);
  CHECK("dup2", value(RUN("dup2", fd, copy)) == copy);
  CHECK("close", success(RUN("close", copy)) && error(RUN("fcntl", copy, 1)) == 9);
  CHECK("dup3", value(RUN("dup3", fd, copy, 524288)) == copy &&
                    value(RUN("fcntl", copy, 1)) == 1);
  RUN("close", copy);
  zx_value vectors = bytes(32), first = bytes(2), second = bytes(3);
  put(vectors, 8, 2);
  put(vectors, 24, 3);
  zx_value iov = zx_props("buffer", vectors, "pointers",
                          zx_list(zx_list(0, first), zx_list(16, second)));
  RUN("lseek", fd, 0, 0);
  CHECK("readv", value(RUN("readv", fd, iov, 2)) == 5 && word(vectors, 0) == 0 &&
                     zxv_as_number(zx_get(first, 0)) == 72);
  CHECK("writev", value(RUN("writev", fd, iov, 2)) == 5 && word(vectors, 16) == 0);
  CHECK("preadv", value(RUN("preadv", fd, iov, 2, 0, 0)) == 5);
  CHECK("pwritev", value(RUN("pwritev", fd, iov, 2, 0, 0)) == 5);
  CHECK("preadv2", value(RUN("preadv2", fd, iov, 2, 0, 0, 0)) == 5);
  CHECK("pwritev2", value(RUN("pwritev2", fd, iov, 2, 0, 0, 0)) == 5);
  CHECK("utime", success(RUN("utime", path, 0)));
  CHECK("utimes", success(RUN("utimes", path, 0)));
  CHECK("futimesat", success(RUN("futimesat", -100, path, 0)));
  CHECK("utimensat", success(RUN("utimensat", -100, path, 0, 0)));
  zx_value statx = bytes(256);
  CHECK("statx",
        success(RUN("statx", -100, path, 0, 2047, statx)) && (word(statx, 0) & 512));
  int directory = value(RUN("open", ".", 65536, 0));
  CHECK("getdents", value(RUN("getdents", directory, bytes(4096), 4096)) > 0);
  RUN("lseek", directory, 0, 0);
  CHECK("getdents64", value(RUN("getdents64", directory, bytes(4096), 4096)) > 0);
  CHECK("fchdir", success(RUN("fchdir", directory)));
  RUN("close", directory);
  zx_value cwd = bytes(4096);
  CHECK("getcwd", value(RUN("getcwd", cwd, 4096)) > 1 && word(cwd, 0) % 256 == 47);
  CHECK("mkdir", success(RUN("mkdir", "directory", 448)));
  CHECK("chdir", success(RUN("chdir", "directory")) && success(RUN("chdir", "..")));
  CHECK("rmdir", success(RUN("rmdir", "directory")) &&
                     error(RUN("access", "directory", 0)) == 2);
  CHECK("mkdirat", success(RUN("mkdirat", -100, "directory-at", 448)));
  CHECK("unlinkat", success(RUN("unlinkat", -100, "directory-at", 512)));
  CHECK("link", success(RUN("link", path, "hardlink")));
  CHECK("linkat", success(RUN("linkat", -100, path, -100, "hardlink-at", 0)));
  CHECK("symlink", success(RUN("symlink", path, "symlink")));
  CHECK("symlinkat", success(RUN("symlinkat", path, -100, "symlink-at")));
  CHECK("readlink", value(RUN("readlink", "symlink", data, 16)) == 4 &&
                        word(data, 0) == 0x656c6966);
  CHECK("readlinkat", value(RUN("readlinkat", -100, "symlink-at", data, 16)) == 4);
  CHECK("rename", success(RUN("rename", "hardlink", "renamed")));
  CHECK("renameat", success(RUN("renameat", -100, "hardlink-at", -100, "renamed-at")));
  CHECK("renameat2",
        success(RUN("renameat2", -100, "renamed-at", -100, "renamed-at2", 1)));
  CHECK("unlink",
        success(RUN("unlink", "renamed")) && error(RUN("access", "renamed", 0)) == 2);
  int created = value(RUN("creat", "created", 384));
  CHECK("creat", created >= 0);
  RUN("close", created);
  int at = value(RUN("openat", -100, "created", 0));
  CHECK("openat", at >= 0);
  RUN("close", at);
  zx_value how = bytes(24);
  int at2 = value(RUN("openat2", -100, "created", how, 24));
  CHECK("openat2", at2 >= 0);
  RUN("close", at2);
  int memfd = value(RUN("memfd_create", "ziran-coverage", 1));
  CHECK("memfd_create", memfd >= 0 && value(RUN("write", memfd, "ZX", 2)) == 2);
  RUN("close", memfd);
  int destination = value(RUN("open", "copy", 578, 384));
  CHECK("sendfile", value(RUN("sendfile", destination, fd, bytes(8), 5)) == 5);
  CHECK("copy_file_range",
        value(RUN("copy_file_range", fd, bytes(8), destination, bytes(8), 5, 0)) == 5);
  RUN("close", destination);
  RUN("close", fd);
}

static void polling(void) {
  zx_value pipe = bytes(8), data = bytes(8);
  CHECK("pipe", success(RUN("pipe", pipe)));
  int reader = word(pipe, 0), writer = word(pipe, 4);
  RUN("write", writer, "zx", 2);
  CHECK("ioctl", success(RUN("ioctl", reader, 0x541b, data)) && word(data, 0) == 2);
  zx_value poll = bytes(8);
  put(poll, 0, reader);
  put(poll, 4, 1);
  CHECK("poll", value(RUN("poll", poll, 1, 0)) == 1 && (word(poll, 4) >> 16) == 1);
  CHECK("ppoll", value(RUN("ppoll", poll, 1, bytes(16), 0, 8)) == 1);
  zx_value set = bytes(128);
  put(set, (reader / 32) * 4, 1U << (reader % 32));
  CHECK("select", value(RUN("select", reader + 1, set, 0, 0, bytes(16))) == 1);
  put(set, (reader / 32) * 4, 1U << (reader % 32));
  CHECK("pselect6", value(RUN("pselect6", reader + 1, set, 0, 0, bytes(16), 0)) == 1);
  int epoll = value(RUN("epoll_create", 1));
  CHECK("epoll_create", epoll >= 0);
  zx_value event = bytes(12);
  put(event, 0, 1);
  put(event, 4, 1234);
  CHECK("epoll_ctl", success(RUN("epoll_ctl", epoll, 1, reader, event)));
  zx_value ready = bytes(12);
  CHECK("epoll_wait",
        value(RUN("epoll_wait", epoll, ready, 1, 0)) == 1 && word(ready, 4) == 1234);
  CHECK("epoll_pwait", value(RUN("epoll_pwait", epoll, ready, 1, 0, 0, 8)) == 1);
  CHECK("epoll_pwait2",
        value(RUN("epoll_pwait2", epoll, ready, 1, bytes(16), 0, 8)) == 1);
  RUN("close", epoll);
  int other = value(RUN("epoll_create1", 524288));
  CHECK("epoll_create1", other >= 0 && value(RUN("fcntl", other, 1)) == 1);
  RUN("close", other);
  RUN("close", reader);
  RUN("close", writer);
  CHECK("pipe2", success(RUN("pipe2", pipe, 524288)) &&
                     value(RUN("fcntl", word(pipe, 0), 1)) == 1);
  RUN("close", word(pipe, 0));
  RUN("close", word(pipe, 4));
  int counter = value(RUN("eventfd", 7));
  CHECK("eventfd", counter >= 0 && value(RUN("read", counter, data, 8)) == 8 &&
                       word(data, 0) == 7);
  RUN("close", counter);
  counter = value(RUN("eventfd2", 9, 524288));
  CHECK("eventfd2", counter >= 0 && value(RUN("read", counter, data, 8)) == 8 &&
                        word(data, 0) == 9);
  RUN("close", counter);
  CHECK("futex", value(RUN("futex", bytes(4), 129, 1, 0, 0, 0)) == 0);
}

static void sockets(void) {
  zx_value pair = bytes(8), data = bytes(16);
  CHECK("socketpair", success(RUN("socketpair", 1, 1, 0, pair)));
  int a = word(pair, 0), b = word(pair, 4);
  CHECK("sendto", value(RUN("sendto", a, "hello", 5, 0, 0, 0)) == 5);
  CHECK("recvfrom", value(RUN("recvfrom", b, data, 16, 0, 0, 0)) == 5 &&
                        word(data, 0) == 0x6c6c6568);
  zx_value length = bytes(4), option = bytes(4);
  put(length, 0, 4);
  CHECK("getsockopt",
        success(RUN("getsockopt", a, 1, 3, option, length)) && word(option, 0) == 1);
  put(option, 0, 65536);
  CHECK("setsockopt", success(RUN("setsockopt", a, 1, 7, option, 4)));
  zx_value vectors = bytes(16), message = bytes(56);
  put(vectors, 8, 5);
  put(message, 24, 1);
  zx_value iov = zx_props("buffer", vectors, "pointers", zx_list(zx_list(0, data)));
  zx_value msg = zx_props("buffer", message, "pointers", zx_list(zx_list(16, iov)));
  CHECK("sendmsg", value(RUN("sendmsg", a, msg, 0)) == 5 && word(message, 16) == 0);
  CHECK("recvmsg",
        value(RUN("recvmsg", b, msg, 0)) == 5 && word(data, 0) == 0x6c6c6568);
  CHECK("shutdown",
        success(RUN("shutdown", a, 1)) && value(RUN("read", b, data, 1)) == 0);
  RUN("close", a);
  RUN("close", b);
  int server = value(RUN("socket", 2, 1, 0));
  CHECK("socket", server >= 0);
  zx_value address = bytes(16);
  put(address, 0, 2);
  put(address, 4, 0x0100007f);
  CHECK("bind", success(RUN("bind", server, address, 16)));
  CHECK("listen", success(RUN("listen", server, 2)));
  put(length, 0, 16);
  CHECK("getsockname", success(RUN("getsockname", server, address, length)) &&
                           word(length, 0) == 16 && word(address, 0) > 2);
  int client = value(RUN("socket", 2, 1, 0));
  CHECK("connect", success(RUN("connect", client, address, 16)));
  int peer = value(RUN("accept", server, 0, 0));
  CHECK("accept", peer >= 0 && value(RUN("write", client, "hi", 2)) == 2 &&
                      value(RUN("read", peer, data, 2)) == 2);
  put(length, 0, 16);
  CHECK("getpeername",
        success(RUN("getpeername", client, address, length)) && word(length, 0) == 16);
  RUN("close", peer);
  RUN("close", client);
  client = value(RUN("socket", 2, 1, 0));
  RUN("connect", client, address, 16);
  peer = value(RUN("accept4", server, 0, 0, 524288));
  CHECK("accept4", peer >= 0 && value(RUN("fcntl", peer, 1)) == 1);
  RUN("close", peer);
  RUN("close", client);
  RUN("close", server);
}

static void transfers(void) {
  zx_value left = bytes(8), right = bytes(8), data = bytes(16);
  RUN("pipe", left);
  RUN("pipe", right);
  int a = word(left, 0), b = word(left, 4), c = word(right, 0), d = word(right, 4);
  RUN("write", b, "ZX", 2);
  CHECK("tee", value(RUN("tee", a, d, 2, 0)) == 2 &&
                   value(RUN("read", c, data, 2)) == 2 && word(data, 0) == 0x585a);
  CHECK("splice", value(RUN("splice", a, 0, d, 0, 2, 0)) == 2 &&
                      value(RUN("read", c, data, 2)) == 2);
  zx_value vector = bytes(16);
  put(vector, 8, 2);
  zx_value iov = zx_props("buffer", vector, "pointers", zx_list(zx_list(0, data)));
  CHECK("vmsplice", value(RUN("vmsplice", b, iov, 1, 0)) == 2 &&
                        value(RUN("read", a, bytes(2), 2)) == 2);
  RUN("close", a);
  RUN("close", b);
  RUN("close", c);
  RUN("close", d);
  int pid = value(RUN0("getpid"));
  zx_value destination = bytes(2), local = bytes(16);
  put(local, 8, 2);
  zx_value local_iov =
      zx_props("buffer", local, "pointers", zx_list(zx_list(0, destination)));
  CHECK("process_vm_readv",
        value(RUN("process_vm_readv", pid, local_iov, 1, iov, 1, 0)) == 2 &&
            word(vector, 0) == 0 && zxv_as_number(zx_get(destination, 0)) == 90);
  zx_set(destination, 0, 65);
  CHECK("process_vm_writev",
        value(RUN("process_vm_writev", pid, local_iov, 1, iov, 1, 0)) == 2 &&
            word(local, 0) == 0 && zxv_as_number(zx_get(data, 0)) == 65);
  zx_value pair = bytes(8);
  RUN("socketpair", 1, 2, 0, pair);
  a = word(pair, 0);
  b = word(pair, 4);
  zx_value message = bytes(64);
  put(message, 24, 1);
  zx_value msg = zx_props("buffer", message, "pointers", zx_list(zx_list(16, iov)));
  CHECK("sendmmsg",
        value(RUN("sendmmsg", a, msg, 1, 0)) == 1 && word(message, 56) == 2);
  CHECK("recvmmsg",
        value(RUN("recvmmsg", b, msg, 1, 0, 0)) == 1 && word(message, 56) == 2);
  RUN("close", a);
  RUN("close", b);
  int pidfd = value(RUN("pidfd_open", pid, 0));
  CHECK("pidfd_open", pidfd >= 0);
  CHECK("pidfd_send_signal", success(RUN("pidfd_send_signal", pidfd, 0, 0, 0)));
  RUN("close", pidfd);
  CHECK("arch_prctl", success(RUN("arch_prctl", 0x1003, bytes(8))));
  int fd = value(RUN("open", "locked", 578, 384));
  CHECK("flock", success(RUN("flock", fd, 6)) && success(RUN("flock", fd, 8)));
  RUN("close", fd);
}

static void attributes(void) {
  int fd = value(RUN("open", "attributes", 578, 384));
  zx_value data = bytes(256);
  CHECK("setxattr", success(RUN("setxattr", "attributes", "user.ziran", "ZX", 2, 0)));
  CHECK("getxattr",
        value(RUN("getxattr", "attributes", "user.ziran", data, 256)) == 2 &&
            word(data, 0) == 0x585a);
  CHECK("listxattr", value(RUN("listxattr", "attributes", data, 256)) >= 11);
  CHECK("removexattr", success(RUN("removexattr", "attributes", "user.ziran")));
  CHECK("lsetxattr", success(RUN("lsetxattr", "attributes", "user.ziran", "ZX", 2, 0)));
  CHECK("lgetxattr",
        value(RUN("lgetxattr", "attributes", "user.ziran", data, 256)) == 2);
  CHECK("llistxattr", value(RUN("llistxattr", "attributes", data, 256)) >= 11);
  CHECK("lremovexattr", success(RUN("lremovexattr", "attributes", "user.ziran")));
  CHECK("fsetxattr", success(RUN("fsetxattr", fd, "user.ziran", "ZX", 2, 0)));
  CHECK("fgetxattr", value(RUN("fgetxattr", fd, "user.ziran", data, 256)) == 2);
  CHECK("flistxattr", value(RUN("flistxattr", fd, data, 256)) >= 11);
  CHECK("fremovexattr", success(RUN("fremovexattr", fd, "user.ziran")));
  zx_value setting = bytes(16);
  put(setting, 8, 2);
  zx_value args =
      zx_props("buffer", setting, "pointers", zx_list(zx_list(0, zx("ZX"))));
  CHECK("setxattrat",
        success(RUN("setxattrat", -100, "attributes", 0, "user.ziran", args, 16)));
  args = zx_props("buffer", setting, "pointers", zx_list(zx_list(0, data)));
  CHECK("getxattrat",
        value(RUN("getxattrat", -100, "attributes", 0, "user.ziran", args, 16)) == 2 &&
            word(data, 0) % 65536 == 0x585a);
  CHECK("listxattrat",
        value(RUN("listxattrat", -100, "attributes", 0, data, 256)) >= 11);
  CHECK("removexattrat",
        success(RUN("removexattrat", -100, "attributes", 0, "user.ziran")));
  RUN("close", fd);
  CHECK("mknod", success(RUN("mknod", "fifo", 4096 | 384, 0)));
  CHECK("mknodat", success(RUN("mknodat", -100, "fifo-at", 4096 | 384, 0)));
  int notify = value(RUN0("inotify_init"));
  CHECK("inotify_init", notify >= 0);
  int watch = value(RUN("inotify_add_watch", notify, ".", 256));
  CHECK("inotify_add_watch", watch >= 0);
  int created = value(RUN("creat", "watched", 384));
  RUN("close", created);
  CHECK("read", value(RUN("read", notify, data, 256)) >= 16 && word(data, 0) == watch &&
                    (word(data, 4) & 256));
  CHECK("inotify_rm_watch", success(RUN("inotify_rm_watch", notify, watch)));
  RUN("close", notify);
  notify = value(RUN("inotify_init1", 524288));
  CHECK("inotify_init1", notify >= 0 && value(RUN("fcntl", notify, 1)) == 1);
  RUN("close", notify);
  fd = value(RUN("open", "attributes", 0));
  CHECK("syncfs", success(RUN("syncfs", fd)));
  RUN("close", fd);
}

static void memory(void) {
  CHECK("brk", value(RUN("brk", 0)) > 0);
  zx_value mapping = RUN("mmap", 0, 4096, 3, 34, -1, 0);
  CHECK("mmap", success(mapping));
  zx_value address = zx_list(zx_get(mapping, "low"), zx_get(mapping, "high"));
  CHECK("mprotect", success(RUN("mprotect", address, 4096, 1)));
  CHECK("madvise", success(RUN("madvise", address, 4096, 0)));
  CHECK("msync", success(RUN("msync", address, 4096, 4)));
  CHECK("mincore", success(RUN("mincore", address, 4096, bytes(1))));
  CHECK("mlock", success(RUN("mlock", address, 4096)));
  CHECK("munlock", success(RUN("munlock", address, 4096)));
  CHECK("mlock2", success(RUN("mlock2", address, 4096, 1)));
  CHECK("munlockall", success(RUN0("munlockall")));
  mapping = RUN("mremap", address, 4096, 8192, 1);
  CHECK("mremap", success(mapping));
  address = zx_list(zx_get(mapping, "low"), zx_get(mapping, "high"));
  CHECK("munmap", success(RUN("munmap", address, 8192)));
  CHECK("membarrier", success(RUN("membarrier", 0, 0, 0)));
  int memory = value(RUN("memfd_create", "wide-offset", 0));
  zx_value wide = RUN("lseek", memory, zx_list(1, 2097152), 0);
  CHECK("lseek", error(wide) == 0 &&
                     zxv_equal(zx_get(wide, "value"), zxv_undefined()) &&
                     zxv_as_number(zx_get(wide, "low")) == 1 &&
                     zxv_as_number(zx_get(wide, "high")) == 2097152);
  RUN("close", memory);
  zx_value failure = RUN("open", "does-not-exist", 0);
  CHECK("open", error(failure) == 2 && value(failure) == -1 &&
                    zxv_as_number(zx_get(failure, "low")) == 4294967295.0 &&
                    zxv_as_number(zx_get(failure, "high")) == 4294967295.0);
  CHECK("read", value(RUN("read", -1, bytes(0), 0)) == -1);
}

static void signals(void) {
  int pid = value(RUN0("getpid"));
  zx_value mask = bytes(8), previous = bytes(8), pending = bytes(8);
  put(mask, 0, 512);
  CHECK("rt_sigprocmask", success(RUN("rt_sigprocmask", 0, mask, previous, 8)));
  int signal_fd = value(RUN("signalfd", -1, mask, 8));
  CHECK("signalfd", signal_fd >= 0);
  CHECK("kill", success(RUN("kill", pid, 10)));
  CHECK("rt_sigpending",
        success(RUN("rt_sigpending", pending, 8)) && (word(pending, 0) & 512));
  zx_value info = bytes(128);
  CHECK("read", value(RUN("read", signal_fd, info, 128)) == 128 &&
                    word(info, 0) == 10 && word(info, 12) == pid);
  RUN("close", signal_fd);
  signal_fd = value(RUN("signalfd4", -1, mask, 8, 524288));
  CHECK("signalfd4", signal_fd >= 0 && value(RUN("fcntl", signal_fd, 1)) == 1);
  CHECK("tkill", success(RUN("tkill", pid, 10)));
  CHECK("rt_sigtimedwait",
        value(RUN("rt_sigtimedwait", mask, info, bytes(16), 8)) == 10 &&
            word(info, 16) == pid);
  CHECK("tgkill", success(RUN("tgkill", pid, pid, 10)));
  RUN("read", signal_fd, info, 128);
  CHECK("rt_sigaction", success(RUN("rt_sigaction", 10, 0, bytes(32), 8)));
  put(info, 0, 10);
  put(info, 8, 0xffffffffU);
  put(info, 16, pid);
  put(info, 20, value(RUN0("getuid")));
  CHECK("rt_sigqueueinfo", success(RUN("rt_sigqueueinfo", pid, 10, info)));
  RUN("read", signal_fd, info, 128);
  put(info, 8, 0xffffffffU);
  put(info, 16, pid);
  put(info, 20, value(RUN0("getuid")));
  CHECK("rt_tgsigqueueinfo", success(RUN("rt_tgsigqueueinfo", pid, pid, 10, info)));
  RUN("read", signal_fd, info, 128);
  RUN("close", signal_fd);
  RUN("rt_sigprocmask", 2, previous, 0, 8);
  zx_value event = bytes(64), timer = bytes(4), setting = bytes(32);
  put(event, 12, 1);
  CHECK("timer_create", success(RUN("timer_create", 1, event, timer)));
  int id = word(timer, 0);
  put(setting, 24, 1000000);
  CHECK("timer_settime", success(RUN("timer_settime", id, 0, setting, bytes(32))));
  CHECK("timer_gettime", success(RUN("timer_gettime", id, bytes(32))));
  CHECK("timer_getoverrun", value(RUN("timer_getoverrun", id)) == 0);
  CHECK("timer_delete", success(RUN("timer_delete", id)));
}

static void allocation_churn(void) {
  /* Cross normal collection thresholds while allocating ABI records, property
     keys and descriptors. Returned strings and borrowed buffers must stay live. */
  int intact = 1;
  for (int i = 0; i < 2000; i++) {
    zx_value abi = zx_linux_abi(), name = bytes(390);
    if (!zxv_equal(zx_get(abi, "architecture"), zx("x86_64")) ||
        !success(RUN("uname", pointer(name, 0))) || word(name, 0) != 0x756e694c) {
      intact = 0;
    }
  }
  CHECK("uname", intact);
}

int main(void) {
  identity();
  clocks();
  credentials();
  processes();
  ipc();
  files();
  polling();
  sockets();
  transfers();
  attributes();
  memory();
  signals();
  allocation_churn();
  return 0;
}
