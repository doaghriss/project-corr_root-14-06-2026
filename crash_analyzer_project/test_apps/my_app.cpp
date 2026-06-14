/*
 * my_app.cpp — Test Application with UNIQUE crashes
 * 
 * Crashes NOT present in crash_simulator:
 *   - SIGPIPE  (13) : Broken pipe
 *   - SIGALRM  (14) : Alarm clock / timeout
 *   - SIGXCPU  (24) : CPU time limit exceeded
 *   - SIGTRAP  (5)  : Trace/breakpoint trap
 *   - SIGSYS   (31) : Bad system call
 *   - SIGPWR   (30) : Power fail/restart
 *   - SIGURG   (23) : Urgent I/O condition
 *   - SIGPROF  (27) : Profiling timer expired
 *   - SIGVTALRM(26) : Virtual timer expired
 *   - SIGXFSZ  (25) : File size limit exceeded
 *   - SIGCHLD  (17) : Child status changed
 *   - SIGTSTP  (20) : Terminal stop
 *
 * Usage:
 *   ./my_app --help          Show all crash types
 *   ./my_app --sigpipe       Trigger SIGPIPE
 *   ./my_app --sigalrm       Trigger SIGALRM (timeout)
 *   ./my_app --sigxcpu       Trigger SIGXCPU (CPU limit)
 *   ./my_app --sigtrap       Trigger SIGTRAP (breakpoint)
 *   ./my_app --sigsys        Trigger SIGSYS (bad syscall)
 *   ./my_app --sigpwr        Trigger SIGPWR (power fail)
 *   ./my_app --sigurg        Trigger SIGURG (urgent IO)
 *   ./my_app --sigprof       Trigger SIGPROF (profiling timer)
 *   ./my_app --sigvtalrm     Trigger SIGVTALRM (virtual timer)
 *   ./my_app --sigxfsz       Trigger SIGXFSZ (file size limit)
 *   ./my_app --sigchld       Trigger SIGCHLD (child exit)
 *   ./my_app --sigtstp       Trigger SIGTSTP (terminal stop)
 *   ./my_app --all           Run all crashes in subprocesses
 */

#include <iostream>
#include <string>
#include <cstring>
#include <csignal>
#include <cstdlib>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/prctl.h>
#include <fcntl.h>
#include <cerrno>
#include <chrono>
#include <thread>

// ─── Helper: print crash info ────────────────────────────────────────────────
static void print_crash_header(const std::string& name, const std::string& desc) {
    std::cout << "\n══════════════════════════════════════════════════\n";
    std::cout << " Crash: " << name << "\n";
    std::cout << "📝 " << desc << "\n";
    std::cout << "══════════════════════════════════════════════════\n";
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #1 : SIGPIPE (Signal 13) — Broken Pipe
// ══════════════════════════════════════════════════════════════════════════
// Write to a closed pipe → kernel sends SIGPIPE
static void crash_sigpipe() {
    print_crash_header("SIGPIPE", "Broken pipe — writing to a closed pipe");
    
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        perror("pipe");
        return;
    }
    
    // Close the read end immediately
    close(pipefd[0]);
    
    // Writing to a pipe with no reader triggers SIGPIPE
    const char* msg = "Hello, this will trigger SIGPIPE!";
    write(pipefd[1], msg, strlen(msg));
    
    close(pipefd[1]);
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #2 : SIGALRM (Signal 14) — Alarm Clock / Timeout
// ═══════════════════════════════════════════════════════════════════════════
// Set an alarm for 1 second, then sleep forever → SIGALRM kills us
static void crash_sigalrm() {
    print_crash_header("SIGALRM", "Alarm clock — timeout via alarm()");
    
    // Ensure SIGALRM is not ignored
    signal(SIGALRM, SIG_DFL);
    
    // Schedule alarm in 1 second
    alarm(1);
    
    std::cout << "⏳ Waiting for alarm (1s)...\n";
    // Sleep forever — alarm will interrupt this
    while (true) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #3 : SIGXCPU (Signal 24) — CPU Time Limit Exceeded
// ═══════════════════════════════════════════════════════════════════════════
// Set a 2-second CPU limit via setrlimit, then busy-loop
static void crash_sigxcpu() {
    print_crash_header("SIGXCPU", "CPU time limit exceeded via setrlimit");
    
    struct rlimit rl;
    rl.rlim_cur = 2;  // 2 seconds of CPU time
    rl.rlim_max = 2;
    
    if (setrlimit(RLIMIT_CPU, &rl) != 0) {
        perror("setrlimit(RLIMIT_CPU)");
        return;
    }
    
    std::cout << "🔥 Busy-looping for 2 seconds of CPU time...\n";
    volatile long long counter = 0;
    while (true) {
        ++counter;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #4 : SIGTRAP (Signal 5) — Trace/Breakpoint Trap
// ═══════════════════════════════════════════════════════════════════════════
// Use __builtin_trap() to trigger a breakpoint exception
static void crash_sigtrap() {
    print_crash_header("SIGTRAP", "Trace/breakpoint trap via __builtin_trap()");
    
    std::cout << "💥 Triggering __builtin_trap()...\n";
    __builtin_trap();
    
    // Alternative: raise(SIGTRAP);
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #5 : SIGSYS (Signal 31) — Bad System Call
// ═══════════════════════════════════════════════════════════════════════════
// Invoke syscall() with an invalid syscall number
static void crash_sigsys() {
    print_crash_header("SIGSYS", "Bad system call — invalid syscall number");
    
    // Ensure SIGSYS is not ignored
    signal(SIGSYS, SIG_DFL);
    
    std::cout << "💥 Calling syscall(-1)...\n";
    
    // syscall() with invalid number triggers SIGSYS
    syscall(-1);
    
    // Alternative on x86_64: inline asm with invalid syscall
    // asm volatile("syscall" : : "a"(999999));
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #6 : SIGPWR (Signal 30) — Power Fail/Restart
// ══════════════════════════════════════════════════════════════════════════
// Send SIGPWR to self (simulates power failure signal)
static void crash_sigpwr() {
    print_crash_header("SIGPWR", "Power fail/restart signal");
    
    signal(SIGPWR, SIG_DFL);
    
    std::cout << "⚡ Sending SIGPWR to self...\n";
    raise(SIGPWR);
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #7 : SIGURG (Signal 23) — Urgent I/O Condition
// ═══════════════════════════════════════════════════════════════════════════
// Send SIGURG to self (normally sent on out-of-band data)
static void crash_sigurg() {
    print_crash_header("SIGURG", "Urgent I/O condition");
    
    signal(SIGURG, SIG_DFL);
    
    std::cout << " Sending SIGURG to self...\n";
    raise(SIGURG);
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #8 : SIGPROF (Signal 27) — Profiling Timer Expired
// ═══════════════════════════════════════════════════════════════════════════
// Set a profiling timer via setitimer(ITIMER_PROF) → triggers SIGPROF
static void crash_sigprof() {
    print_crash_header("SIGPROF", "Profiling timer expired");
    
    signal(SIGPROF, SIG_DFL);
    
    struct itimerval timer;
    timer.it_interval.tv_sec = 0;
    timer.it_interval.tv_usec = 0;
    timer.it_value.tv_sec = 1;     // Fire after 1 second
    timer.it_value.tv_usec = 0;
    
    if (setitimer(ITIMER_PROF, &timer, nullptr) != 0) {
        perror("setitimer(ITIMER_PROF)");
        return;
    }
    
    std::cout << "⏱️  Waiting for profiling timer (1s)...\n";
    volatile long long counter = 0;
    while (true) {
        ++counter;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #9 : SIGVTALRM (Signal 26) — Virtual Timer Expired
// ═══════════════════════════════════════════════════════════════════════════
// Set a virtual timer via setitimer(ITIMER_VIRTUAL) → triggers SIGVTALRM
static void crash_sigvtalrm() {
    print_crash_header("SIGVTALRM", "Virtual timer expired");
    
    signal(SIGVTALRM, SIG_DFL);
    
    struct itimerval timer;
    timer.it_interval.tv_sec = 0;
    timer.it_interval.tv_usec = 0;
    timer.it_value.tv_sec = 1;     // Fire after 1 second
    timer.it_value.tv_usec = 0;
    
    if (setitimer(ITIMER_VIRTUAL, &timer, nullptr) != 0) {
        perror("setitimer(ITIMER_VIRTUAL)");
        return;
    }
    
    std::cout << "⏱️  Waiting for virtual timer (1s)...\n";
    volatile long long counter = 0;
    while (true) {
        ++counter;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #10 : SIGXFSZ (Signal 25) — File Size Limit Exceeded
// ═══════════════════════════════════════════════════════════════════════════
// Set a tiny file size limit, then write a large file
static void crash_sigxfsz() {
    print_crash_header("SIGXFSZ", "File size limit exceeded");
    
    struct rlimit rl;
    rl.rlim_cur = 1024;   // 1 KB limit
    rl.rlim_max = 1024;
    
    if (setrlimit(RLIMIT_FSIZE, &rl) != 0) {
        perror("setrlimit(RLIMIT_FSIZE)");
        return;
    }
    
    std::cout << "📝 Writing to file with 1KB limit...\n";
    
    int fd = open("/tmp/test_sigxfsz.dat", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }
    
    // Write 10 KB — should trigger SIGXFSZ after 1 KB
    char buffer[4096];
    memset(buffer, 'A', sizeof(buffer));
    
    for (int i = 0; i < 10; ++i) {
        ssize_t written = write(fd, buffer, sizeof(buffer));
        if (written < 0) {
            perror("write");
            break;
        }
    }
    
    close(fd);
    unlink("/tmp/test_sigxfsz.dat");
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #11 : SIGCHLD (Signal 17) — Child Status Changed
// ═══════════════════════════════════════════════════════════════════════════
// Fork a child that exits immediately, with SIGCHLD set to default (terminate)
static void crash_sigchld() {
    print_crash_header("SIGCHLD", "Child status changed (with SIG_DFL)");
    
    // Set SIGCHLD to default action (terminate parent)
    signal(SIGCHLD, SIG_DFL);
    
    std::cout << "👶 Forking child process...\n";
    
    pid_t pid = fork();
    if (pid == 0) {
        // Child: exit immediately
        _exit(42);
    } else if (pid > 0) {
        // Parent: wait — but SIGCHLD with SIG_DFL will terminate us
        std::cout << "⏳ Parent waiting for child...\n";
        waitpid(pid, nullptr, 0);
    } else {
        perror("fork");
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #12 : SIGTSTP (Signal 20) — Terminal Stop
// ═══════════════════════════════════════════════════════════════════════════
// Send SIGTSTP to self (like Ctrl+Z)
static void crash_sigtstp() {
    print_crash_header("SIGTSTP", "Terminal stop signal (Ctrl+Z)");
    
    signal(SIGTSTP, SIG_DFL);
    
    std::cout << "️  Sending SIGTSTP to self...\n";
    raise(SIGTSTP);
}

// ═══════════════════════════════════════════════════════════════════════════
//  CRASH #ALL : Run all crashes in subprocesses
// ═══════════════════════════════════════════════════════════════════════════
static void crash_all() {
    std::cout << "\n🚀 Running ALL 12 unique crashes in subprocesses...\n\n";
    
    struct CrashTest {
        const char* flag;
        void (*func)();
    };
    
    CrashTest tests[] = {
        {"--sigpipe",  crash_sigpipe},
        {"--sigalrm",  crash_sigalrm},
        {"--sigxcpu",  crash_sigxcpu},
        {"--sigtrap",  crash_sigtrap},
        {"--sigsys",   crash_sigsys},
        {"--sigpwr",   crash_sigpwr},
        {"--sigurg",   crash_sigurg},
        {"--sigprof",  crash_sigprof},
        {"--sigvtalrm",crash_sigvtalrm},
        {"--sigxfsz",  crash_sigxfsz},
        {"--sigchld",  crash_sigchld},
        {"--sigtstp",  crash_sigtstp},
    };
    
    for (const auto& test : tests) {
        pid_t pid = fork();
        if (pid == 0) {
            // Child: run the crash
            test.func();
            _exit(1);
        } else if (pid > 0) {
            // Parent: wait for child
            int status;
            waitpid(pid, &status, 0);
            
            if (WIFSIGNALED(status)) {
                std::cout << "✅ Child killed by signal " << WTERMSIG(status) << "\n";
            } else {
                std::cout << "️  Child exited with code " << WEXITSTATUS(status) << "\n";
            }
        } else {
            perror("fork");
        }
    }
    
    std::cout << "\n🎉 All crashes completed!\n";
}

// ─── Help ────────────────────────────────────────────────────────────────────
static void print_help(const char* prog) {
    std::cout << "my_app — Test Application with 12 Unique Crashes\n\n";
    std::cout << "Usage: " << prog << " <option>\n\n";
    std::cout << "Options:\n";
    std::cout << "  --sigpipe    SIGPIPE  (13)  Broken pipe\n";
    std::cout << "  --sigalrm    SIGALRM  (14)  Alarm clock / timeout\n";
    std::cout << "  --sigxcpu    SIGXCPU  (24)  CPU time limit exceeded\n";
    std::cout << "  --sigtrap    SIGTRAP  (5)   Trace/breakpoint trap\n";
    std::cout << "  --sigsys     SIGSYS   (31)  Bad system call\n";
    std::cout << "  --sigpwr     SIGPWR   (30)  Power fail/restart\n";
    std::cout << "  --sigurg     SIGURG   (23)  Urgent I/O condition\n";
    std::cout << "  --sigprof    SIGPROF  (27)  Profiling timer expired\n";
    std::cout << "  --sigvtalrm  SIGVTALRM(26)  Virtual timer expired\n";
    std::cout << "  --sigxfsz    SIGXFSZ  (25)  File size limit exceeded\n";
    std::cout << "  --sigchld    SIGCHLD  (17)  Child status changed\n";
    std::cout << "  --sigtstp    SIGTSTP  (20)  Terminal stop\n";
    std::cout << "  --all        Run all 12 crashes in subprocesses\n";
    std::cout << "  --help       Show this help\n";
}

// ─── Main ───────────────────────────────────────────────────────────────────
int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_help(argv[0]);
        return 1;
    }
    
    std::string arg(argv[1]);
    
    if (arg == "--help" || arg == "-h") {
        print_help(argv[0]);
        return 0;
    }
    else if (arg == "--sigpipe")   crash_sigpipe();
    else if (arg == "--sigalrm")   crash_sigalrm();
    else if (arg == "--sigxcpu")   crash_sigxcpu();
    else if (arg == "--sigtrap")   crash_sigtrap();
    else if (arg == "--sigsys")    crash_sigsys();
    else if (arg == "--sigpwr")    crash_sigpwr();
    else if (arg == "--sigurg")    crash_sigurg();
    else if (arg == "--sigprof")   crash_sigprof();
    else if (arg == "--sigvtalrm") crash_sigvtalrm();
    else if (arg == "--sigxfsz")   crash_sigxfsz();
    else if (arg == "--sigchld")   crash_sigchld();
    else if (arg == "--sigtstp")   crash_sigtstp();
    else if (arg == "--all")       crash_all();
    else {
        std::cerr << "❌ Unknown option: " << arg << "\n";
        print_help(argv[0]);
        return 1;
    }
    
    return 0;
}