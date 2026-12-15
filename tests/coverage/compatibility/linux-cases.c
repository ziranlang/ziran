/* Real kernel operations issued by a C99 -> ZX program in a temporary working
   directory. Every CHECK names a pinned syscall. Neither unavailable syscalls
   nor rejected argument probes count as successful behavior coverage. */
#include <ziran_linux.h>
#include <zx.h>

/* A saved image targets one kernel ABI. Pointer fields follow userspace
   width, while x32 uses 64-bit kernel time and IPC structures. */
#if defined(CASE_I386)
#define ARCH "i386"
#define PTR 4
#define TIME_WORD 4
#elif defined(CASE_X32)
#define ARCH "x32"
#define PTR 4
#define TIME_WORD 8
#else
#define ARCH "x86_64"
#define PTR 8
#define TIME_WORD 8
#endif
#define MSG_LEN (PTR == 8 ? 56 : 28)
#define SIG_DATA (PTR == 8 ? 16 : 12)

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
  CHECK("uname", zxv_equal(zx_get(abi, "architecture"), zx(ARCH)) &&
                     zxv_as_number(zx_get(abi, "pointerBytes")) == PTR &&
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
  CHECK("clock_gettime", success(RUN("clock_gettime", 1, now)) &&
                             (word(now, 0) > 0 || word(now, TIME_WORD) > 0));
  CHECK("clock_getres",
        success(RUN("clock_getres", 1, later)) && word(later, TIME_WORD) > 0);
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
  put(setting, 3 * TIME_WORD, 1);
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
  CHECK("get_robust_list", success(RUN("get_robust_list", 0, robust, length)) &&
                               word(length, 0) == 3 * PTR);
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
                      word(info, SIG_DATA) == child && word(info, 8) == 1);
  CHECK("exit_group", word(info, SIG_DATA + 8) == 39);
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
#if defined(CASE_I386)
  CHECK("semtimedop_time64",
        success(RUN("semtimedop_time64", semaphore, operation, 1, bytes(16))) &&
            value(RUN("semctl", semaphore, 0, 12, 0)) == 6);
#else
  CHECK("semop", success(RUN("semop", semaphore, operation, 1)) &&
                     value(RUN("semctl", semaphore, 0, 12, 0)) == 6);
  CHECK("semtimedop", success(RUN("semtimedop", semaphore, operation, 1, bytes(16))) &&
                          value(RUN("semctl", semaphore, 0, 12, 0)) == 5);
#endif
  RUN("semctl", semaphore, 0, 0, 0);
  int queue = value(RUN("msgget", 0, 512 | 384));
  CHECK("msgget", queue >= 0);
  zx_value message = bytes(16), received = bytes(16);
  put(message, 0, 1);
  put(message, PTR, 0x585a);
  CHECK("msgsnd", success(RUN("msgsnd", queue, message, 2, 0)));
  CHECK("msgrcv", value(RUN("msgrcv", queue, received, 8, 0, 2048)) == 2 &&
                      word(received, 0) == 1 && word(received, PTR) == 0x585a);
  zx_value metadata = bytes(256);
  CHECK("msgctl", success(RUN("msgctl", queue, 2, metadata)) &&
                      word(metadata, TIME_WORD == 4 ? 64 : 80) == 0 &&
                      word(metadata, TIME_WORD == 4 ? 68 : 88) >= 2);
  RUN("msgctl", queue, 0, 0);
  int shared = value(RUN("shmget", 0, 4096, 512 | 384));
  CHECK("shmget", shared >= 0);
  zx_value mapping = RUN("shmat", shared, 0, 0);
  CHECK("shmat", success(mapping));
  CHECK("shmctl", success(RUN("shmctl", shared, 2, metadata)) &&
                      word(metadata, TIME_WORD == 4 ? 36 : 48) == 4096);
  CHECK("shmdt", success(RUN("shmdt", zx_list(zx_get(mapping, "low"),
                                              zx_get(mapping, "high")))));
  RUN("shmctl", shared, 0, 0);
  /* Kernel mqueue names omit the leading slash used by libc mq_open. */
  zx_value name =
      zxv_concat(zx("ziran-coverage-"), zxv_to_string(zx_get(RUN0("getpid"), "value")));
  zx_value attr = bytes(64);
  put(attr, TIME_WORD, 4);
  put(attr, TIME_WORD * 2, 16);
  int mailbox = value(RUN("mq_open", name, 524482, 384, attr));
  CHECK("mq_open", mailbox >= 0);
  /* Unlink immediately so even a later failure leaves no named queue behind. */
  CHECK("mq_unlink", success(RUN("mq_unlink", name)));
  CHECK("mq_getsetattr", success(RUN("mq_getsetattr", mailbox, 0, attr)) &&
                             word(attr, TIME_WORD) == 4 &&
                             word(attr, TIME_WORD * 2) == 16);
  CHECK("mq_timedsend", success(RUN("mq_timedsend", mailbox, "ZX", 2, 3, 0)));
  zx_value priority = bytes(4);
  CHECK("mq_timedreceive",
        value(RUN("mq_timedreceive", mailbox, received, 16, priority, 0)) == 2 &&
            word(received, 0) % 65536 == 0x585a && word(priority, 0) == 3);
#if defined(CASE_I386)
  CHECK("mq_timedsend_time64",
        success(RUN("mq_timedsend_time64", mailbox, "ok", 2, 5, bytes(16))));
  CHECK("mq_timedreceive_time64", value(RUN("mq_timedreceive_time64", mailbox, received,
                                            16, priority, bytes(16))) == 2 &&
                                      word(received, 0) % 65536 == 0x6b6f &&
                                      word(priority, 0) == 5);
#endif
  zx_value notification = bytes(64);
  put(notification, PTR + 4, 1);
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
#if defined(CASE_I386)
  CHECK("fstatat64", success(RUN("fstatat64", -100, path, bytes(96), 0)));
  CHECK("stat64", success(RUN("stat64", path, bytes(96))));
  CHECK("fstat64", success(RUN("fstat64", fd, bytes(96))));
  CHECK("lstat64", success(RUN("lstat64", path, bytes(96))));
#else
  CHECK("newfstatat", success(RUN("newfstatat", -100, path, bytes(144), 0)));
#endif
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
#if defined(CASE_I386)
  CHECK("sync_file_range", success(RUN("sync_file_range", fd, 0, 0, 5, 0, 7)));
#else
  CHECK("sync_file_range", success(RUN("sync_file_range", fd, 0, 5, 7)));
#endif
  CHECK("ftruncate",
        success(RUN("ftruncate", fd, 3)) && value(RUN("lseek", fd, 0, 2)) == 3);
  CHECK("truncate",
        success(RUN("truncate", path, 9)) && value(RUN("lseek", fd, 0, 2)) == 9);
#if defined(CASE_I386)
  CHECK("fallocate", success(RUN("fallocate", fd, 0, 0, 0, 4096, 0)) &&
                         value(RUN("lseek", fd, 0, 2)) == 4096);
  CHECK("fadvise64", success(RUN("fadvise64", fd, 0, 0, 4096, 0)));
  CHECK("fadvise64_64", success(RUN("fadvise64_64", fd, 0, 0, 4096, 0, 0)));
  CHECK("readahead", success(RUN("readahead", fd, 0, 0, 4096)));
  CHECK("fcntl64", success(RUN("fcntl64", fd, 1)));
#else
  CHECK("fallocate", success(RUN("fallocate", fd, 0, 0, 4096)) &&
                         value(RUN("lseek", fd, 0, 2)) == 4096);
  CHECK("fadvise64", success(RUN("fadvise64", fd, 0, 0, 0)));
  CHECK("readahead", success(RUN("readahead", fd, 0, 4096)));
#endif
  CHECK("fcntl", success(RUN("fcntl", fd, 1)));
  int copy = value(RUN("dup", fd));
  CHECK("dup", copy >= 0 && value(RUN("lseek", copy, 0, 2)) == 4096);
  CHECK("dup2", value(RUN("dup2", fd, copy)) == copy);
  CHECK("close", success(RUN("close", copy)) && error(RUN("fcntl", copy, 1)) == 9);
  CHECK("dup3", value(RUN("dup3", fd, copy, 524288)) == copy &&
                    value(RUN("fcntl", copy, 1)) == 1);
  RUN("close", copy);
  zx_value vectors = bytes(32), first = bytes(2), second = bytes(3);
  put(vectors, PTR, 2);
  put(vectors, 3 * PTR, 3);
  zx_value iov = zx_props("buffer", vectors, "pointers",
                          zx_list(zx_list(0, first), zx_list(2 * PTR, second)));
  RUN("lseek", fd, 0, 0);
  CHECK("readv", value(RUN("readv", fd, iov, 2)) == 5 && word(vectors, 0) == 0 &&
                     zxv_as_number(zx_get(first, 0)) == 72);
  CHECK("writev", value(RUN("writev", fd, iov, 2)) == 5 && word(vectors, 2 * PTR) == 0);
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
#if defined(CASE_I386)
  CHECK("_newselect", value(RUN("_newselect", reader + 1, set, 0, 0, bytes(8))) == 1);
  zx_value args = bytes(20);
  put(args, 0, reader + 1);
  zx_value descriptor = zx_props("buffer", args, "pointers",
                                 zx_list(zx_list(4, set), zx_list(16, bytes(8))));
  CHECK("select", value(RUN("select", descriptor)) == 1);
#else
  CHECK("select", value(RUN("select", reader + 1, set, 0, 0, bytes(16))) == 1);
#endif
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
  put(vectors, PTR, 5);
  put(message, 3 * PTR, 1);
  zx_value iov = zx_props("buffer", vectors, "pointers", zx_list(zx_list(0, data)));
  zx_value msg =
      zx_props("buffer", message, "pointers", zx_list(zx_list(2 * PTR, iov)));
  CHECK("sendmsg",
        value(RUN("sendmsg", a, msg, 0)) == 5 && word(message, 2 * PTR) == 0);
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
#if defined(CASE_I386)
  int peer = value(RUN("accept4", server, 0, 0, 0));
  CHECK("accept4", peer >= 0);
#else
  int peer = value(RUN("accept", server, 0, 0));
  CHECK("accept", peer >= 0 && value(RUN("write", client, "hi", 2)) == 2 &&
                      value(RUN("read", peer, data, 2)) == 2);
#endif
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
  put(vector, PTR, 2);
  zx_value iov = zx_props("buffer", vector, "pointers", zx_list(zx_list(0, data)));
  CHECK("vmsplice", value(RUN("vmsplice", b, iov, 1, 0)) == 2 &&
                        value(RUN("read", a, bytes(2), 2)) == 2);
  RUN("close", a);
  RUN("close", b);
  RUN("close", c);
  RUN("close", d);
  int pid = value(RUN0("getpid"));
  zx_value destination = bytes(2), local = bytes(16);
  put(local, PTR, 2);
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
  put(message, 3 * PTR, 1);
  zx_value msg =
      zx_props("buffer", message, "pointers", zx_list(zx_list(2 * PTR, iov)));
  CHECK("sendmmsg",
        value(RUN("sendmmsg", a, msg, 1, 0)) == 1 && word(message, MSG_LEN) == 2);
#if defined(CASE_I386)
  CHECK("recvmmsg_time64",
        value(RUN("recvmmsg_time64", b, msg, 1, 0, bytes(16))) == 1 &&
            word(message, MSG_LEN) == 2);
  RUN("sendmmsg", a, msg, 1, 0);
#endif
  CHECK("recvmmsg",
        value(RUN("recvmmsg", b, msg, 1, 0, 0)) == 1 && word(message, MSG_LEN) == 2);
  RUN("close", a);
  RUN("close", b);
  int pidfd = value(RUN("pidfd_open", pid, 0));
  CHECK("pidfd_open", pidfd >= 0);
  CHECK("pidfd_send_signal", success(RUN("pidfd_send_signal", pidfd, 0, 0, 0)));
  RUN("close", pidfd);
  CHECK("arch_prctl", value(RUN("arch_prctl", 0x1011)) == 1);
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
#if defined(CASE_I386)
  zx_value params = bytes(24);
  put(params, 4, 4096);
  put(params, 8, 3);
  put(params, 12, 34);
  put(params, 16, 0xffffffffU);
  zx_value mapping = RUN("mmap", params);
#else
  zx_value mapping = RUN("mmap", 0, 4096, 3, 34, -1, 0);
#endif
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
#if defined(CASE_I386)
  zx_value page = RUN("mmap2", 0, 4096, 3, 34, -1, 0);
  CHECK("mmap2", success(page) && success(RUN("munmap", zx_get(page, "value"), 4096)));
#elif !defined(CASE_X32)
  int memory = value(RUN("memfd_create", "wide-offset", 0));
  zx_value wide = RUN("lseek", memory, zx_list(1, 2097152), 0);
  CHECK("lseek", error(wide) == 0 &&
                     zxv_equal(zx_get(wide, "value"), zxv_undefined()) &&
                     zxv_as_number(zx_get(wide, "low")) == 1 &&
                     zxv_as_number(zx_get(wide, "high")) == 2097152);
  RUN("close", memory);
#endif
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
            word(info, SIG_DATA) == pid);
#if defined(CASE_I386)
  CHECK("rt_sigtimedwait_time64",
        success(RUN("kill", pid, 10)) &&
            value(RUN("rt_sigtimedwait_time64", mask, info, bytes(16), 8)) == 10 &&
            word(info, SIG_DATA) == pid);
#endif
  CHECK("tgkill", success(RUN("tgkill", pid, pid, 10)));
  RUN("read", signal_fd, info, 128);
  CHECK("rt_sigaction", success(RUN("rt_sigaction", 10, 0, bytes(32), 8)));
  put(info, 0, 10);
  put(info, 8, 0xffffffffU);
  put(info, SIG_DATA, pid);
  put(info, SIG_DATA + 4, value(RUN0("getuid")));
  CHECK("rt_sigqueueinfo", success(RUN("rt_sigqueueinfo", pid, 10, info)));
  RUN("read", signal_fd, info, 128);
  put(info, 8, 0xffffffffU);
  put(info, SIG_DATA, pid);
  put(info, SIG_DATA + 4, value(RUN0("getuid")));
  CHECK("rt_tgsigqueueinfo", success(RUN("rt_tgsigqueueinfo", pid, pid, 10, info)));
  RUN("read", signal_fd, info, 128);
  RUN("close", signal_fd);
  RUN("rt_sigprocmask", 2, previous, 0, 8);
  zx_value event = bytes(64), timer = bytes(4), setting = bytes(32);
  put(event, PTR + 4, 1);
  CHECK("timer_create", success(RUN("timer_create", 1, event, timer)));
  int id = word(timer, 0);
  put(setting, 3 * TIME_WORD, 1000000);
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
    if (!zxv_equal(zx_get(abi, "architecture"), zx(ARCH)) ||
        !success(RUN("uname", pointer(name, 0))) || word(name, 0) != 0x756e694c) {
      intact = 0;
    }
  }
  CHECK("uname", intact);
}

#if defined(CASE_I386)
static void legacy_and_time64(void) {
  int uid = value(RUN0("getuid32")), gid = value(RUN0("getgid32"));
  CHECK("getuid32", uid == value(RUN0("getuid")));
  CHECK("getgid32", gid == value(RUN0("getgid")));
  CHECK("geteuid32", value(RUN0("geteuid32")) == value(RUN0("geteuid")));
  CHECK("getegid32", value(RUN0("getegid32")) == value(RUN0("getegid")));
  zx_value ids = bytes(12);
  CHECK("getresuid32",
        success(RUN("getresuid32", ids, pointer(ids, 4), pointer(ids, 8))) &&
            word(ids, 0) == uid);
  CHECK("getresgid32",
        success(RUN("getresgid32", ids, pointer(ids, 4), pointer(ids, 8))) &&
            word(ids, 0) == gid);
  CHECK("getgroups32",
        value(RUN("getgroups32", 0, 0)) == value(RUN("getgroups", 0, 0)));
  CHECK("setuid32", success(RUN("setuid32", uid)));
  CHECK("setgid32", success(RUN("setgid32", gid)));
  CHECK("setreuid32", success(RUN("setreuid32", uid, uid)));
  CHECK("setregid32", success(RUN("setregid32", gid, gid)));
  CHECK("setresuid32", success(RUN("setresuid32", uid, uid, uid)));
  CHECK("setresgid32", success(RUN("setresgid32", gid, gid, gid)));
  CHECK("setfsuid32", value(RUN("setfsuid32", uid)) == uid);
  CHECK("setfsgid32", value(RUN("setfsgid32", gid)) == gid);
  CHECK("nice", success(RUN("nice", 0)));
  CHECK("ugetrlimit", success(RUN("ugetrlimit", 7, bytes(8))));
  int fd = value(RUN("open", "file", 2));
  CHECK("chown32", success(RUN("chown32", "file", uid, gid)));
  CHECK("lchown32", success(RUN("lchown32", "file", uid, gid)));
  CHECK("fchown32", success(RUN("fchown32", fd, uid, gid)));
  CHECK("truncate64", success(RUN("truncate64", "file", 11, 0)));
  CHECK("ftruncate64", success(RUN("ftruncate64", fd, 12, 0)));
  zx_value end = bytes(8);
  CHECK("_llseek", success(RUN("_llseek", fd, 0, 0, end, 2)) && word(end, 0) == 12);
  CHECK("statfs64", success(RUN("statfs64", ".", 84, bytes(84))));
  CHECK("fstatfs64", success(RUN("fstatfs64", fd, 84, bytes(84))));
  CHECK("utimensat_time64", success(RUN("utimensat_time64", -100, "file", 0, 0)));
  int dest = value(RUN("open", "copy", 2));
  CHECK("sendfile64", value(RUN("sendfile64", dest, fd, bytes(8), 5)) == 5);
  RUN("close", dest);
  RUN("close", fd);
  zx_value now = bytes(16);
  CHECK("clock_gettime64",
        success(RUN("clock_gettime64", 0, now)) && word(now, 0) > 1700000000);
  CHECK("clock_getres_time64",
        success(RUN("clock_getres_time64", 1, now)) && word(now, 8) > 0);
  CHECK("clock_nanosleep_time64",
        success(RUN("clock_nanosleep_time64", 1, 0, bytes(16), 0)));
  CHECK("clock_adjtime64", success(RUN("clock_adjtime64", 0, bytes(208))));
  CHECK("sched_rr_get_interval_time64",
        success(RUN("sched_rr_get_interval_time64", 0, now)));
  CHECK("pselect6_time64",
        value(RUN("pselect6_time64", 0, 0, 0, 0, bytes(16), 0)) == 0);
  CHECK("ppoll_time64", value(RUN("ppoll_time64", 0, 0, bytes(16), 0, 8)) == 0);
  CHECK("futex_time64", value(RUN("futex_time64", bytes(4), 129, 1, 0, 0, 0)) == 0);
  int timer = value(RUN("timerfd_create", 1, 0));
  CHECK("timerfd_settime64", success(RUN("timerfd_settime64", timer, 0, bytes(32), 0)));
  CHECK("timerfd_gettime64", success(RUN("timerfd_gettime64", timer, bytes(32))));
  RUN("close", timer);
  zx_value timer_id = bytes(4);
  RUN("timer_create", 1, 0, timer_id);
  CHECK("timer_settime64",
        success(RUN("timer_settime64", word(timer_id, 0), 0, bytes(32), 0)));
  CHECK("timer_gettime64",
        success(RUN("timer_gettime64", word(timer_id, 0), bytes(32))));
  RUN("timer_delete", word(timer_id, 0));
  int child = value(RUN0("fork"));
  if (child == 0) {
    RUN("exit", 23);
  }
  zx_value status = bytes(4);
  CHECK("waitpid", child > 0 && value(RUN("waitpid", child, status, 0)) == child &&
                       word(status, 0) == (23 << 8));
  zx_value sock = bytes(12);
  put(sock, 0, 1);
  put(sock, 4, 1);
  fd = value(RUN("socketcall", 1, sock));
  CHECK("socketcall", fd >= 0);
  RUN("close", fd);
}
#endif

/* These checks run only inside the disposable, diskless coverage guest. */
#if defined(CASE_GUEST)
/* Keep clock changes and mount operations inside the diskless guest. */
static void guest_mounts(void) {
  RUN("mkdir", "new-mount", 448);
  int context = value(RUN("fsopen", "tmpfs", 1));
  CHECK("fsopen", context >= 0);
  CHECK("fsconfig", success(RUN("fsconfig", context, 1, "size", "1m", 0)) &&
                        success(RUN("fsconfig", context, 6, 0, 0, 0)));
  int tree = value(RUN("fsmount", context, 1, 0));
  CHECK("fsmount", tree >= 0);
  RUN("close", context);
  CHECK("move_mount", success(RUN("move_mount", tree, "", -100, "new-mount", 4)));
  RUN("close", tree);
  int mounted = value(RUN("open_tree", -100, "new-mount", 524288));
  CHECK("open_tree", mounted >= 0);
  int picked = value(RUN("fspick", -100, "new-mount", 1));
  CHECK("fspick", picked >= 0);
  RUN("close", picked);
  zx_value attributes = bytes(32);
  put(attributes, 0, 1);
  zx_value info = bytes(128);
  CHECK("mount_setattr",
        success(RUN("mount_setattr", mounted, "", 4096, attributes, 32)) &&
            success(RUN("statfs", "new-mount", info)) && word(info, 0) == 0x01021994 &&
            (word(info, TIME_WORD == 4 ? 44 : 80) & 1));
  RUN("close", mounted);
  RUN("umount2", "new-mount", 0);
}

static void guest_aio(void) {
  /* A sync request needs no borrowed data pointer after submission. Validate
     completion using its user token, result and secondary error fields. */
  zx_value storage = bytes(8);
  CHECK("io_setup", success(RUN("io_setup", 4, storage)) && word(storage, 0) != 0);
  zx_value ctx = zx_list(word(storage, 0), word(storage, 4));
  int file = value(RUN("open", "async-file", 578, 384));
  RUN("write", file, "async", 5);
  zx_value request = bytes(64), event = bytes(32), timeout = bytes(16);
  put(request, 0, 0x5a58);
  put(request, 16, 2);
  put(request, 20, file);
  put(timeout, 0, 1);
  zx_value list =
      zx_props("buffer", bytes(PTR), "pointers", zx_list(zx_list(0, request)));
  CHECK("io_submit", value(RUN("io_submit", ctx, 1, list)) == 1);
  CHECK("io_getevents", value(RUN("io_getevents", ctx, 1, 1, event, timeout)) == 1 &&
                            word(event, 0) == 0x5a58 && word(event, 16) == 0 &&
                            word(event, 24) == 0);
  put(request, 0, 0x5a59);
  CHECK("io_pgetevents",
        value(RUN("io_submit", ctx, 1, list)) == 1 &&
            value(RUN("io_pgetevents", ctx, 1, 1, event, timeout, 0)) == 1 &&
            word(event, 0) == 0x5a59 && word(event, 16) == 0);
#if defined(CASE_I386)
  put(request, 0, 0x5a60);
  CHECK("io_pgetevents_time64",
        value(RUN("io_submit", ctx, 1, list)) == 1 &&
            value(RUN("io_pgetevents_time64", ctx, 1, 1, event, timeout, 0)) == 1 &&
            word(event, 0) == 0x5a60 && word(event, 16) == 0);
#endif
  CHECK("io_destroy", success(RUN("io_destroy", ctx)));
  RUN("close", file);
  zx_value params = bytes(120);
  int ring = value(RUN("io_uring_setup", 4, params));
  CHECK("io_uring_setup", ring >= 0 && word(params, 0) == 4 && word(params, 4) >= 4);
  zx_value files = bytes(4);
  int counter = value(RUN("eventfd2", 0, 0));
  put(files, 0, counter);
  CHECK("io_uring_register", success(RUN("io_uring_register", ring, 2, files, 1)) &&
                                 success(RUN("io_uring_register", ring, 3, 0, 0)));
  RUN("close", counter);
  CHECK("io_uring_enter", value(RUN("io_uring_enter", ring, 0, 0, 1, 0, 0)) == 0);
  RUN("close", ring);
}

static void guest_policy(void) {
  zx_value now = bytes(16);
  CHECK("clock_settime",
        success(RUN("clock_gettime", 0, now)) && success(RUN("clock_settime", 0, now)));
  CHECK("settimeofday",
        success(RUN("gettimeofday", now, 0)) && success(RUN("settimeofday", now, 0)));
#if defined(CASE_I386)
  CHECK("clock_settime64", success(RUN("clock_gettime64", 0, now)) &&
                               success(RUN("clock_settime64", 0, now)));
#endif
  zx_value policy = bytes(4);
  CHECK("get_mempolicy",
        success(RUN("get_mempolicy", policy, 0, 0, 0, 0)) && word(policy, 0) == 0);
  CHECK("set_mempolicy", success(RUN("set_mempolicy", 4, 0, 0)) &&
                             success(RUN("get_mempolicy", policy, 0, 0, 0, 0)) &&
                             word(policy, 0) == 4 &&
                             success(RUN("set_mempolicy", 0, 0, 0)));
  CHECK("mlockall", success(RUN("mlockall", 6)) && success(RUN0("munlockall")));
  int fd = value(RUN("memfd_secret", 0));
  CHECK("memfd_secret", fd >= 0 && success(RUN("ftruncate", fd, 4096)));
  RUN("close", fd);
  CHECK("futex_wake", value(RUN("futex_wake", bytes(4), 1, 1, 2)) == 0);
}

static void guest_files(void) {
  zx_value ids = bytes(256), query = bytes(32), metadata = bytes(1024);
  put(query, 0, 32);
  CHECK("listns", value(RUN("listns", query, ids, 32, 0)) > 0 && word(ids, 0) != 0);
  put(query, 8, 0xffffffffU);
  put(query, 12, 0xffffffffU);
  CHECK("listmount",
        value(RUN("listmount", query, ids, 32, 0)) > 0 && word(ids, 0) != 0);
  put(query, 8, word(ids, 0));
  put(query, 12, word(ids, 4));
  put(query, 16, 2);
  CHECK("statmount", success(RUN("statmount", query, metadata, 1024, 0)) &&
                         word(metadata, 40) == word(ids, 0) &&
                         word(metadata, 44) == word(ids, 4));
  int subtree = value(RUN("open_tree_attr", -100, ".", 1, bytes(32), 32));
  CHECK("open_tree_attr", subtree >= 0);
  RUN("close", subtree);
  int file = value(RUN("open", "sample", 578, 384));
  RUN("write", file, "ZX", 2);
  zx_value range = bytes(16), stats = bytes(40);
  CHECK("cachestat",
        success(RUN("cachestat", file, range, stats, 0)) && word(stats, 0) == 1);
  zx_value attrs = bytes(24);
  CHECK("file_getattr", success(RUN("file_getattr", -100, "sample", attrs, 24, 0)));
  put(attrs, 0, word(attrs, 0) | 128);
  CHECK("file_setattr",
        success(RUN("file_setattr", -100, "sample", attrs, 24, 0)) &&
            success(RUN("file_getattr", -100, "sample", metadata, 24, 0)) &&
            (word(metadata, 0) & 128));
  zx_value handle = bytes(136), mount_id = bytes(4);
  put(handle, 0, 128);
  CHECK("name_to_handle_at",
        success(RUN("name_to_handle_at", -100, "sample", handle, mount_id, 0)) &&
            word(handle, 0) <= 128 && word(mount_id, 0) != 0);
  int reopened = value(RUN("open_by_handle_at", file, handle, 0));
  zx_value readback = bytes(4);
  CHECK("open_by_handle_at", reopened >= 0 &&
                                 value(RUN("read", reopened, readback, 2)) == 2 &&
                                 word(readback, 0) == 0x585a);
  RUN("close", reopened);
  int watcher = value(RUN("fanotify_init", 3, 0));
  CHECK("fanotify_init", watcher >= 0);
#if defined(CASE_I386)
  /* i386 splits the 64-bit event mask over adjacent argument words. */
  CHECK("fanotify_mark",
        success(RUN("fanotify_mark", watcher, 1, 32, 0, -100, "sample")));
#else
  CHECK("fanotify_mark", success(RUN("fanotify_mark", watcher, 1, 32, -100, "sample")));
#endif
  RUN("close", watcher);
  int pid = value(RUN0("getpid"));
  int process = value(RUN("pidfd_open", pid, 0));
  int duplicate = value(RUN("pidfd_getfd", process, file, 0));
  CHECK("pidfd_getfd", duplicate >= 0 && value(RUN("lseek", duplicate, 0, 1)) == 2);
  CHECK("kcmp", value(RUN("kcmp", pid, pid, 0, file, duplicate)) == 0);
  RUN("close", duplicate);
  RUN("close", process);
  RUN("close", file);
}

static void guest_pages(void) {
#if defined(CASE_I386)
  zx_value mapping = RUN("mmap2", 0, 8192, 3, 34, -1, 0);
#else
  zx_value mapping = RUN("mmap", 0, 8192, 3, 34, -1, 0);
#endif
  zx_value address = zx_list(zx_get(mapping, "low"), zx_get(mapping, "high"));
  CHECK("mbind", success(mapping) && success(RUN("mbind", address, 8192, 4, 0, 0, 0)));
  zx_value nodes = bytes(8);
  put(nodes, 0, 1);
  CHECK("set_mempolicy_home_node",
        success(RUN("mbind", address, 8192, 2, nodes, 2, 0)) &&
            success(RUN("set_mempolicy_home_node", address, 8192, 0, 0)));
  int key = value(RUN("pkey_alloc", 0, 0));
  CHECK("pkey_alloc", key > 0);
  CHECK("pkey_mprotect", success(RUN("pkey_mprotect", address, 8192, 3, key)) &&
                             success(RUN("pkey_mprotect", address, 8192, 3, 0)));
  CHECK("pkey_free", success(RUN("pkey_free", key)));
  zx_value vec = bytes(16);
  put(vec, 0, zxv_as_number(zx_get(mapping, "low")));
  if (PTR == 8) {
    put(vec, 4, zxv_as_number(zx_get(mapping, "high")));
  }
  put(vec, PTR, 8192);
  int self = value(RUN("pidfd_open", value(RUN0("getpid")), 0));
  CHECK("process_madvise", value(RUN("process_madvise", self, vec, 1, 4, 0)) == 8192);
  RUN("close", self);
  RUN("munmap", address, 8192);
#if !defined(CASE_I386)
  /* The sealed page is released when this short-lived process exits. */
  mapping = RUN("mmap", 0, 4096, 1, 34, -1, 0);
  address = zx_list(zx_get(mapping, "low"), zx_get(mapping, "high"));
  CHECK("mseal", success(mapping) && success(RUN("mseal", address, 4096, 0)) &&
                     error(RUN("mprotect", address, 4096, 3)) == 1);
#endif
}

static void guest_waits(void) {
  /* A matching futex value and an expired absolute deadline must result in
     ETIMEDOUT. An unsupported syscall or a bad pointer is a test failure. */
  zx_value a = bytes(4), b = bytes(4), waiters = bytes(48);
  put(waiters, 16, 2);
  put(waiters, 40, 2);
  zx_value wait =
      zx_props("buffer", waiters, "pointers", zx_list(zx_list(8, a), zx_list(32, b)));
  CHECK("futex_wait", error(RUN("futex_wait", a, 0, 1, 2, bytes(16), 1)) == 110);
  CHECK("futex_waitv", error(RUN("futex_waitv", wait, 2, 0, bytes(16), 1)) == 110);
  CHECK("futex_requeue", value(RUN("futex_requeue", wait, 0, 1, 1)) == 0);
  zx_value head = bytes(8), size = bytes(8);
  RUN("get_robust_list", 0, head, size);
  zx_value original = zx_list(word(head, 0), word(head, 4));
  CHECK("set_robust_list",
        word(size, 0) > 0 && success(RUN("set_robust_list", original, word(size, 0))));
}

static void guest_system(void) {
  int ns = value(RUN("open", "/proc/self/ns/uts", 0));
  CHECK("setns", ns >= 0 && success(RUN("setns", ns, 0x04000000)));
  RUN("close", ns);
  CHECK("sysfs", value(RUN("sysfs", 3)) > 0 && value(RUN("sysfs", 1, "tmpfs")) >= 0);
  CHECK("syslog", value(RUN("syslog", 10, 0, 0)) > 0);
  zx_value counter = bytes(128), result = bytes(8);
  put(counter, 0, 1);
  put(counter, 4, 128);
  int event = value(RUN("perf_event_open", counter, 0, -1, -1, 0));
  CHECK("perf_event_open",
        event >= 0 && value(RUN("read", event, result, 8)) == 8 && word(result, 0) > 0);
  RUN("close", event);
  zx_value pages =
      zx_props("buffer", bytes(PTR), "pointers", zx_list(zx_list(0, counter)));
  zx_value node = bytes(4);
  put(node, 0, 0xffffffffU);
  CHECK("move_pages",
        success(RUN("move_pages", 0, 1, pages, 0, node, 0)) && word(node, 0) == 0);
  zx_value nodes = bytes(8);
  put(nodes, 0, 1);
  CHECK("migrate_pages", success(RUN("migrate_pages", 0, 2, nodes, nodes)));
#if defined(CASE_I386)
  zx_value old_mask = bytes(4);
  CHECK("sigpending", success(RUN("sigpending", old_mask)));
  CHECK("sigprocmask", success(RUN("sigprocmask", 0, 0, old_mask)));
  CHECK("sgetmask", value(RUN0("sgetmask")) == word(old_mask, 0));
  CHECK("ssetmask", value(RUN("ssetmask", word(old_mask, 0))) == word(old_mask, 0));
  CHECK("sigaction", success(RUN("sigaction", 10, 0, bytes(32))));
  CHECK("olduname", success(RUN("olduname", bytes(390))));
  CHECK("oldolduname", success(RUN("oldolduname", bytes(390))));
  int semaphore = value(RUN("ipc", 2, 0, 1, 896, 0, 0));
  CHECK("ipc", semaphore >= 0 && success(RUN("semctl", semaphore, 0, 0, 0)));
  RUN("mkdir", "legacy-mount", 448);
  RUN("mount", "tmpfs", "legacy-mount", "tmpfs", 0, 0);
  CHECK("umount", success(RUN("umount", "legacy-mount")));
#endif
}

/* The accounting file and all process state belong to the disposable guest. */
static void guest_accounting(void) {
  int file = value(RUN("open", "accounting", 578, 384));
  int enabled = file >= 0 && success(RUN("acct", "accounting"));
  int child = value(RUN0("fork"));
  if (child == 0) {
    RUN("exit", 19);
  }
  zx_value status = bytes(4);
  int reaped = child > 0 && value(RUN("wait4", child, status, 0, 0)) == child;
  int disabled = success(RUN("acct", 0));
  CHECK("acct", enabled && reaped && disabled && word(status, 0) == (19 << 8) &&
                    value(RUN("read", file, bytes(64), 64)) == 64);
  RUN("close", file);
#if defined(CASE_I386)
  zx_value info = bytes(64);
  int fd = value(RUN("open", "legacy-file", 578, 384));
  RUN("ftruncate", fd, 23);
  CHECK("oldfstat", success(RUN("oldfstat", fd, info)) && word(info, 16) == 23);
  RUN("close", fd);
  CHECK("oldstat",
        success(RUN("oldstat", "legacy-file", info)) && word(info, 16) == 23);
  RUN("symlink", "legacy-file", "legacy-link");
  CHECK("oldlstat",
        success(RUN("oldlstat", "legacy-link", info)) && word(info, 16) == 11);
  fd = value(RUN("open", ".", 65536));
  CHECK("readdir", value(RUN("readdir", fd, info, 1)) == 1 && word(info, 0) &&
                       (word(info, 8) & 65535) == 1 && (word(info, 10) & 255) == '.');
  RUN("close", fd);
  zx_value instant = bytes(4);
  CHECK("stime", success(RUN("time", instant)) && success(RUN("stime", instant)));
  CHECK("signal", value(RUN("signal", 10, 1)) == 0 && value(RUN("signal", 10, 0)) == 1);
#endif
}

/* A timer terminates the child while blocked. Returning early from the syscall
 * takes the exit path, which produces a different wait status. */
static int interrupted_wait(int mode) {
  zx_value mask = bytes(8), timer = bytes(4 * TIME_WORD), status = bytes(4);
  put(timer, 3 * TIME_WORD, 50000);
  int child = value(RUN0("fork"));
  if (child == 0) {
    RUN("rt_sigprocmask", 2, mask, 0, 8);
    if (!success(RUN("setitimer", 0, timer, 0))) {
      RUN("exit", 1);
    }
    if (mode == 0) {
      RUN0("pause");
    } else if (mode == 1) {
      RUN("rt_sigsuspend", mask, 8);
    }
#if defined(CASE_I386)
    else {
      RUN("sigsuspend", 0, 0, 0);
    }
#endif
    RUN("exit", 2);
  }
  return child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
         word(status, 0) == 14;
}

static void guest_remap(void) {
  int fd = value(RUN("open", "map-data", 578, 384));
  RUN("ftruncate", fd, 8192);
  zx_value marker = bytes(4), out = bytes(4);
  put(marker, 0, 123456);
  RUN("lseek", fd, 4096, 0);
  RUN("write", fd, marker, 4);
#if defined(CASE_I386)
  zx_value mapping = RUN("mmap2", 0, 8192, 3, 1, fd, 0);
#else
  zx_value mapping = RUN("mmap", 0, 8192, 3, 1, fd, 0);
#endif
  zx_value address = zx_list(zx_get(mapping, "low"), zx_get(mapping, "high"));
  zx_value pipe = bytes(8);
  RUN("pipe", pipe);
  int reader = word(pipe, 0), writer = word(pipe, 4);
  CHECK("remap_file_pages",
        success(mapping) && success(RUN("remap_file_pages", address, 4096, 0, 1, 0)) &&
            value(RUN("write", writer, address, 4)) == 4 &&
            value(RUN("read", reader, out, 4)) == 4 && word(out, 0) == 123456);
  RUN("close", reader);
  RUN("close", writer);
  RUN("close", fd);
  RUN("munmap", address, 8192);
}

static void guest_signals(void) {
  CHECK("pause", interrupted_wait(0));
  CHECK("rt_sigsuspend", interrupted_wait(1));
#if defined(CASE_I386)
  CHECK("sigsuspend", interrupted_wait(2));
#endif
}

static int guest_root_change(void) {
  int child = value(RUN0("fork"));
  if (child == 0) {
    /* Place both roots on temporary mounts in a new mount namespace. The
       original initramfs itself cannot be used as the old root. */
    int ok =
        success(RUN("unshare", 0x20000)) && success(RUN("mkdir", "initial", 448)) &&
        success(RUN("mount", "tmpfs", "initial", "tmpfs", 0, 0)) &&
        success(RUN("chdir", "initial")) && success(RUN("chroot", ".")) &&
        success(RUN("mkdir", "marker", 448)) && success(RUN("mkdir", "next", 448)) &&
        success(RUN("mount", "tmpfs", "next", "tmpfs", 0, 0)) &&
        success(RUN("mkdir", "next/old", 448)) &&
        success(RUN("pivot_root", "next", "next/old")) &&
        success(RUN("access", "/old/marker", 0)) &&
        error(RUN("access", "/marker", 0)) == 2;
    RUN("exit", ok ? 0 : 1);
  }
  zx_value status = bytes(4);
  return child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
         word(status, 0) == 0;
}

/* These volumes, kernel modules and keyrings exist only inside the diskless
   guest. Use the distribution's unmodified text-search module, never a host
   module loader. Each executor returns the guest to its original state. */
static void guest_volumes(void) {
  zx_value info = bytes(24), other = bytes(24);
  int dir = value(RUN("open", "/volume", 65536));
  CHECK("quotactl", success(RUN("quotactl", 0x80000500U, "/dev/ram0", 0, info)) &&
                        word(info, 20) != 0);
  CHECK("quotactl_fd", dir >= 0 &&
                           success(RUN("quotactl_fd", dir, 0x80000500U, 0, other)) &&
                           word(info, 20) == word(other, 20));
  RUN("close", dir);
  CHECK("swapon", success(RUN("swapon", "/dev/ram1", 0)));
  CHECK("swapoff", success(RUN("swapoff", "/dev/ram1")));
  int file = value(RUN("open", "/ts_kmp.ko", 0));
  zx_value module = bytes(131072);
  int size = value(RUN("read", file, module, 131072));
  CHECK("init_module", size > 0 && success(RUN("init_module", module, size, "")) &&
                           success(RUN("access", "/sys/module/ts_kmp", 0)));
  CHECK("delete_module", success(RUN("delete_module", "ts_kmp", 2048)) &&
                             error(RUN("access", "/sys/module/ts_kmp", 0)) == 2);
  CHECK("finit_module", file >= 0 && success(RUN("finit_module", file, "", 0)) &&
                            success(RUN("access", "/sys/module/ts_kmp", 0)) &&
                            success(RUN("delete_module", "ts_kmp", 2048)));
  RUN("close", file);
}

static void guest_kernel_objects(void) {
  /* Exercise the private process keyring with a public test string. */
  int ring = value(RUN("keyctl", 0, -2, 1));
  int key = value(RUN("add_key", "user", "zx-test", "demo", 4, ring));
  CHECK("add_key", ring > 0 && key > 0);
  CHECK("request_key",
        value(RUN("request_key", "user", "zx-test", 0, 0)) == key && key > 0);
  zx_value text = bytes(4);
  CHECK("keyctl", value(RUN("keyctl", 11, key, text, 4)) == 4 &&
                      word(text, 0) == 0x6f6d6564 &&
                      success(RUN("keyctl", 9, key, ring)));
  /* Create an ordinary array map. No BPF program is loaded or attached. */
  zx_value attr = bytes(72);
  put(attr, 0, 2);
  put(attr, 4, 4);
  put(attr, 8, 4);
  put(attr, 12, 2);
  int map = value(RUN("bpf", 0, attr, 72));
  CHECK("bpf", map >= 0 && success(RUN("close", map)));
  int fd = value(RUN("userfaultfd", 1));
  zx_value api = bytes(24);
  put(api, 0, 0xaa);
  CHECK("userfaultfd", fd >= 0 && success(RUN("ioctl", fd, 0xc018aa3fU, api)) &&
                           word(api, 0) == 0xaa && word(api, 16) != 0);
  RUN("close", fd);
  zx_value length = bytes(4), ids = bytes(256);
  put(length, 0, 256);
  int count = value(RUN("lsm_list_modules", ids, length, 0));
  CHECK("lsm_list_modules",
        count > 0 && word(length, 0) == 8 * count && word(ids, 0) != 0);
  zx_value context = bytes(1024);
  put(length, 0, 1024);
  CHECK("lsm_get_self_attr",
        value(RUN("lsm_get_self_attr", 100, context, length, 0)) > 0 &&
            word(context, 0) > 0 && word(length, 0) >= 32);
  /* AppArmor's permprofile command validates the current profile without
     changing it. Re-read the label and check that it stayed identical. */
  int labelSize = word(context, 24);
  const char *command = "permprofile ";
  zx_value request = bytes(1088), after = bytes(1024);
  put(request, 0, word(context, 0));
  put(request, 16, 44 + labelSize);
  put(request, 24, 12 + labelSize);
  for (int i = 0; i < 12; i++) {
    zx_set(request, 32 + i, command[i]);
  }
  for (int i = 0; i < labelSize && i < 992; i++) {
    zx_set(request, 44 + i, zx_get(context, 32 + i));
  }
  int size = word(length, 0);
  int same = labelSize > 0 && labelSize <= 992 &&
             success(RUN("lsm_set_self_attr", 100, request, 44 + labelSize, 0)) &&
             value(RUN("lsm_get_self_attr", 100, after, length, 0)) > 0 &&
             word(length, 0) == size;
  for (int i = 0; i < size && same; i++) {
    same = zxv_equal(zx_get(context, i), zx_get(after, i));
  }
  CHECK("lsm_set_self_attr", same && size == word(length, 0));
  zx_value descriptor = bytes(16);
  CHECK("modify_ldt", value(RUN("modify_ldt", 0, descriptor, 16)) == 0);
  CHECK("ioperm", success(RUN("ioperm", 128, 1, 0)));
  CHECK("iopl", success(RUN("iopl", 0)));
  /* Exercise the image-unload and Ctrl-Alt-Delete policy commands. Neither
     boots a kernel nor initiates a restart. */
  CHECK("kexec_load", success(RUN("kexec_load", 0, 0, 0, 0x3e0000)));
#if !defined(CASE_I386)
  CHECK("kexec_file_load", success(RUN("kexec_file_load", -1, -1, 0, 0, 1)));
#endif
  CHECK("reboot", success(RUN("reboot", 0xfee1deadU, 672274793, 0, 0)) &&
                      success(RUN("reboot", 0xfee1deadU, 672274793, 0x89abcdefU, 0)));
}

static void guest_thread_state(void) {
#if defined(CASE_I386)
  zx_value page = RUN("mmap2", 0, 4096, 3, 34, -1, 0);
#else
  zx_value page = RUN("mmap", 0, 4096, 3, 34, -1, 0);
#endif
  /* A dedicated page gives the kernel the required alignment and lifetime.
     The guest disables libc's own rseq registration before program start. */
  zx_value address = zx_get(page, "value");
  CHECK("rseq", success(page) && success(RUN("rseq", address, 32, 0, 0x53053053)) &&
                    success(RUN("rseq", address, 32, 1, 0x53053053)));
  RUN("munmap", address, 4096);
  /* POLL requests on an empty pipe remain queued. Successful cancellation
     returns EINPROGRESS and posts the completion to the AIO ring. */
  zx_value storage = bytes(8), pipes = bytes(8), request = bytes(64);
  zx_value event = bytes(32), deadline = bytes(16);
  put(deadline, 0, 1);
  RUN("pipe2", pipes, 0);
  RUN("io_setup", 2, storage);
  zx_value ctx = zx_list(word(storage, 0), word(storage, 4));
  put(request, 0, 1234);
  put(request, 16, 5);
  put(request, 20, word(pipes, 0));
  put(request, 24, 1);
  zx_value list =
      zx_props("buffer", bytes(PTR), "pointers", zx_list(zx_list(0, request)));
  CHECK("io_cancel", value(RUN("io_submit", ctx, 1, list)) == 1 &&
                         error(RUN("io_cancel", ctx, request, event)) == 115 &&
                         value(RUN("io_getevents", ctx, 1, 1, event, deadline)) == 1 &&
                         word(event, 0) == 1234 && word(event, 16) == 0);
  RUN("io_destroy", ctx);
  RUN("close", word(pipes, 0));
  RUN("close", word(pipes, 4));
  zx_value status = bytes(4);
  int child = value(RUN0("fork"));
  if (child == 0) {
    int fd = value(RUN("open", "/dev/ptmx", 258));
    int ok = success(RUN0("setsid")) && fd >= 0 &&
             success(RUN("ioctl", fd, 0x40045431U, bytes(4))) &&
             success(RUN("open", "/dev/pts/0", 2)) &&
             success(RUN("open", "/dev/tty", 2));
    zx_value mask = bytes(8);
    put(mask, 0, 1);
    ok = ok && success(RUN("rt_sigprocmask", 0, mask, 0, 8)) &&
         success(RUN0("vhangup")) && error(RUN("open", "/dev/tty", 2)) == 6;
    RUN("exit", ok ? 0 : 1);
  }
  CHECK("vhangup", child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
                       word(status, 0) == 0);
}

static void guest_children(void) {
  zx_value status = bytes(4);
  int child = value(RUN0("fork"));
  if (child == 0) {
    /* A child can volunteer to report its exit to this parent. No other
       processes or memory are accessed. */
    int ok = success(RUN("ptrace", 0, 0, 0, 0));
    RUN("exit", ok ? 42 : 1);
  }
  CHECK("ptrace", child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
                      word(status, 0) == 42 * 256);
  child = value(RUN0("fork"));
  if (child == 0) {
    RUN("kill", value(RUN0("getpid")), 19);
    RUN("exit", 1);
  }
  int handle = value(RUN("pidfd_open", child, 0));
  int stopped = child > 0 && value(RUN("wait4", child, status, 2, 0)) == child &&
                word(status, 0) == 19 * 256 + 127;
  /* With one guest CPU, keep the parent running between the kill and the
     release. The child must still own its address space at release time. */
  zx_value priority = bytes(4);
  put(priority, 0, 1);
  int scheduled = success(RUN("sched_setscheduler", 0, 1, priority));
  int sent = handle >= 0 && success(RUN("pidfd_send_signal", handle, 9, 0, 0));
  int released = sent && success(RUN("process_mrelease", handle, 0));
  RUN("sched_setscheduler", 0, 0, bytes(4));
  CHECK("process_mrelease", scheduled && stopped && released &&
                                value(RUN("wait4", child, status, 0, 0)) == child &&
                                word(status, 0) == 9);
  RUN("close", handle);
  /* A new thread has no interrupted restart block. Linux's default restart
     operation reports EINTR rather than resuming some unrelated wait. */
  child = value(RUN0("fork"));
  if (child == 0) {
    RUN("exit", error(RUN0("restart_syscall")) == 4 ? 0 : 1);
  }
  CHECK("restart_syscall", child > 0 &&
                               value(RUN("wait4", child, status, 0, 0)) == child &&
                               word(status, 0) == 0);
}

static void guest_restrictions(void) {
  zx_value rules = bytes(8), path = bytes(12), status = bytes(4);
  put(rules, 0, 8);
  int ruleset = value(RUN("landlock_create_ruleset", rules, 8, 0));
  CHECK("landlock_create_ruleset",
        ruleset >= 0 && value(RUN("landlock_create_ruleset", 0, 0, 1)) >= 1);
  int dir = value(RUN("open", ".", 0x200000));
  put(path, 0, 8);
  put(path, 8, dir);
  CHECK("landlock_add_rule",
        dir >= 0 && success(RUN("landlock_add_rule", ruleset, 1, path, 0)));
  int child = value(RUN0("fork"));
  if (child == 0) {
    int restricted = success(RUN("prctl", 38, 1, 0, 0, 0)) &&
                     success(RUN("landlock_restrict_self", ruleset, 0)) &&
                     success(RUN("open", ".", 65536)) &&
                     error(RUN("open", "/", 65536)) == 13;
    RUN("exit", restricted ? 0 : 1);
  }
  CHECK("landlock_restrict_self",
        child > 0 && value(RUN("wait4", child, status, 0, 0)) == child &&
            word(status, 0) == 0);
  RUN("close", dir);
  RUN("close", ruleset);
}

/* The guest runner supplies the names from the independently pinned UAPI
   headers. The filter is installed only after the behavior suite. For tagged
   calls the kernel reports its observed syscall number in the errno field,
   without executing the operation. This measures dispatch only. */
static void guest_dispatch(void) {
  zx_value filter = bytes(11 * 8);
  /* Load the low word of argument zero, allow ordinary untagged calls. */
  put(filter, 0, 0x20);
  put(filter, 4, 16);
  put(filter, 8, 0x00010015);
  put(filter, 12, 0x5a584142);
  put(filter, 16, 6);
  put(filter, 20, 0x7fff0000);
  /* Verify the audit architecture and the x32 bit before extracting the
     number. An incorrect calling convention produces a distinct error. */
  put(filter, 24, 0x20);
  put(filter, 28, 4);
  put(filter, 32, 0x05000015);
#if defined(CASE_I386)
  put(filter, 36, 0x40000003);
#else
  put(filter, 36, 0xc000003eU);
#endif
  put(filter, 40, 0x20);
#if defined(CASE_X32)
  put(filter, 48, 0x03000045);
#else
  put(filter, 48, 0x00030045);
#endif
  put(filter, 52, 0x40000000);
  put(filter, 56, 0x54);
  put(filter, 60, 0xffff);
  put(filter, 64, 0x04);
  put(filter, 68, 0x50400);
  put(filter, 72, 0x16);
  put(filter, 80, 6);
  put(filter, 84, 0x50001);
  zx_value program = bytes(2 * PTR);
  put(program, 0, 11);
  zx_value descriptor =
      zx_props("buffer", program, "pointers", zx_list(zx_list(PTR, filter)));
  if (!success(RUN("prctl", 38, 1, 0, 0, 0)) ||
      !success(RUN("seccomp", 1, 0, descriptor))) {
    return;
  }
#if defined(CASE_I386)
  int pid_number = 20;
#else
  int pid_number = 39;
#endif
  if (error(RUN("getpid", 0x5a584142)) != 1024 + pid_number) {
    return;
  }
  const char *names[] = {GUEST_ABI_NAMES};
  int numbers[] = {GUEST_ABI_NUMBERS};
  for (int i = 0; i < GUEST_ABI_COUNT; i++) {
    int observed;
#if !defined(CASE_I386)
    /* Probe-return system calls have a special kernel entry path. Compare
       the named call with a direct UAPI-number call in disposable children,
       keeping the resulting wait statuses separate from ordinary errno. */
    if (numbers[i] == 335 || numbers[i] == 336) {
      int results[2];
      for (int j = 0; j < 2; j++) {
        zx_value key = j == 0 ? zxv_string(names[i])
                              : zx(numbers[i] + (PTR == 4 ? 0x40000000 : 0));
        zx_value status = bytes(4);
        int child = value(RUN0("fork"));
        if (child == 0) {
          int result = error(zx_linux_syscall(key, zx_list(0x5a584142)));
          RUN("exit", result == 71 ? 71 : result == 1024 + numbers[i] ? 1 : 2);
        }
        results[j] = child > 0 && value(RUN("wait4", child, status, 0, 0)) == child
                         ? (int)word(status, 0)
                         : -1;
      }
      int expected = numbers[i] == 335 ? 4 : 71 * 256;
      observed =
          results[0] == results[1] && (results[0] == expected || results[0] == 256)
              ? numbers[i]
              : -1;
      zxv_print(zxv_json_stringify(zx_props("dispatch", zxv_string(names[i]), "number",
                                            observed, "named", results[0], "numeric",
                                            results[1])));
      continue;
    }
#endif
    observed =
        error(zx_linux_syscall(zxv_string(names[i]), zx_list(0x5a584142))) - 1024;
    zxv_print(zxv_json_stringify(
        zx_props("dispatch", zxv_string(names[i]), "number", observed)));
  }
}

static void guest_resources(void) {
  CHECK("pivot_root", guest_root_change());
  zx_value name = bytes(390);
  CHECK("sethostname", success(RUN("sethostname", "zxvm", 4)) &&
                           success(RUN("uname", name)) && word(name, 65) == 0x6d76787a);
  CHECK("setdomainname", success(RUN("setdomainname", "test", 4)) &&
                             success(RUN("uname", name)) &&
                             word(name, 325) == 0x74736574);
  CHECK("setgroups",
        success(RUN("setgroups", 0, 0)) && value(RUN("getgroups", 0, 0)) == 0);
#if defined(CASE_I386)
  /* Allocate an unused i386 TLS descriptor and verify it independently of
     the descriptor used by libc on the current thread. */
  zx_value descriptor = bytes(16), observed = bytes(16);
  put(descriptor, 0, 0xffffffffU);
  put(descriptor, 4, 4096);
  put(descriptor, 8, 4095);
  put(descriptor, 12, 65);
  CHECK("set_thread_area", success(RUN("set_thread_area", descriptor)) &&
                               word(descriptor, 0) != 0xffffffffU);
  put(observed, 0, word(descriptor, 0));
  CHECK("get_thread_area", success(RUN("get_thread_area", observed)) &&
                               word(observed, 4) == 4096 && word(observed, 8) == 4095);
  CHECK("setgroups32",
        success(RUN("setgroups32", 0, 0)) && value(RUN("getgroups32", 0, 0)) == 0);
#endif
  CHECK("unshare", success(RUN("unshare", 512)));
  RUN("mkdir", "mountpoint", 448);
  CHECK("mount", success(RUN("mount", "tmpfs", "mountpoint", "tmpfs", 0, 0)));
  CHECK("umount2", success(RUN("umount2", "mountpoint", 0)));
  CHECK("sync", success(RUN0("sync")));
  int root = value(RUN("open", ".", 65536));
  CHECK("fchroot", root >= 0 && success(RUN("fchroot", root, 0)) &&
                       success(RUN("chdir", "/")) &&
                       value(RUN("getcwd", bytes(8), 8)) == 2 &&
                       error(RUN("access", "/busybox", 0)) == 2);
  RUN("close", root);
  CHECK("chroot", success(RUN("chroot", ".")) && success(RUN("chdir", "/")) &&
                      value(RUN("getcwd", bytes(8), 8)) == 2);
}
#endif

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
#if defined(CASE_I386)
  legacy_and_time64();
#endif
#if defined(CASE_GUEST)
  guest_mounts();
  guest_aio();
  guest_policy();
  guest_files();
  guest_pages();
  guest_waits();
  guest_system();
  guest_accounting();
  guest_remap();
  guest_signals();
  guest_volumes();
  guest_kernel_objects();
  guest_thread_state();
  guest_children();
  guest_restrictions();
  guest_resources();
  guest_dispatch();
#endif
  return 0;
}
