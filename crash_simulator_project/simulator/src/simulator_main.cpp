/*
 * simulator_main.cpp - Standalone Crash Simulator v3.0
 *
 * Objective 1: Independent crash simulator application
 *   - Triggers crashes randomly without manual intervention
 *   - No CLI flags for crash type: scenario driven via config file
 *   - Writes crash_report.csv to OUTPUT_DIR for the analyzer pipeline
 *
 * Usage:
 *   ./crash_simulator              # 1 random crash
 *   ./crash_simulator --count N    # N random crashes
 *   ./crash_simulator --config scenario.cfg  # load scenario config
 */

#include "Simulator.hpp"
#include "CrashTypes.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cstdlib>
#include <csignal>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <filesystem>
#include <map>
#include <chrono>
#include <iomanip>

namespace fs = std::filesystem;
using namespace CrashSimulator;

// ─── Configuration loaded from scenario file ─────────────────────────────────
struct ScenarioConfig {
    int  crash_count    = 1;
    int  intensity      = 5;
    bool random_mode    = true;          // always true: no manual flags
    bool logging        = true;
    std::string coredump_dir = "../crash_analyzer_project/coredumps_input";
    // output_csv: DEPRECATED — simulator ne génère PAS de CSV (seul l'analyzer le fait)
    std::string output_csv = "";  // non utilisé
    int  delay_ms       = 500;           // ms between crashes in multi-run
};

// ─── Parse key=value scenario file ───────────────────────────────────────────
ScenarioConfig loadConfig(const std::string& path) {
    ScenarioConfig cfg;
    std::ifstream f(path);
    if (!f.is_open()) {
        std::cerr << "[Simulator] Config file not found: " << path
                  << " — using defaults.\n";
        return cfg;
    }
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key   = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        if (key == "crash_count")  cfg.crash_count  = std::stoi(value);
        if (key == "intensity")    cfg.intensity     = std::stoi(value);
        if (key == "logging")      cfg.logging       = (value == "true" || value == "1");
        if (key == "coredump_dir") cfg.coredump_dir  = value;
        if (key == "delay_ms")     cfg.delay_ms      = std::stoi(value);
    }
    return cfg;
}

// ─── Enable OS coredumps (Objective 2) ───────────────────────────────────────
static void setupCoredumps(const std::string& dumpDir) {
    // ulimit -c unlimited
    struct rlimit rl;
    rl.rlim_cur = RLIM_INFINITY;
    rl.rlim_max = RLIM_INFINITY;
    if (setrlimit(RLIMIT_CORE, &rl) == 0) {
        std::cout << "   ✅ ulimit -c unlimited set.\n";
    } else {
        perror("   ⚠️  setrlimit(RLIMIT_CORE)");
    }

    // Set kernel core_pattern:  core.<exe>.<pid>.<timestamp>
    // Requires root; we attempt but handle failure gracefully.
    fs::create_directories(dumpDir);
    std::string pattern = dumpDir + "/core.%e.%p.%t";
    std::ofstream kp("/proc/sys/kernel/core_pattern");
    if (kp.is_open()) {
        kp << pattern << "\n";
        std::cout << "   ✅ core_pattern set: " << pattern << "\n";
    } else {
        std::cout << "   ℹ️  Cannot write /proc/sys/kernel/core_pattern "
                     "(run as root for full coredump naming).\n";
        std::cout << "   ℹ️  Coredumps will use default pattern.\n";
    }
}

// ─── Signal handler ───────────────────────────────────────────────────────────
static void sigHandler(int s) {
    std::cout << "\n⚠️  Signal " << s << " received — exiting.\n";
    _exit(s);
}

// ─── main ────────────────────────────────────────────────────────────────────
int main(int argc, char* argv[]) {
    signal(SIGINT,  sigHandler);
    signal(SIGTERM, sigHandler);

    // ── Parse args (no crash-type flags — only count / config) ──────────────
    ScenarioConfig cfg;
    for (int i = 1; i < argc; ++i) {
        std::string arg(argv[i]);
        if ((arg == "--count" || arg == "-n") && i + 1 < argc)
            cfg.crash_count = std::max(1, std::min(200, std::atoi(argv[++i])));
        else if ((arg == "--config" || arg == "-c") && i + 1 < argc)
            cfg = loadConfig(argv[++i]);
        else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: " << argv[0]
                      << " [--count N] [--config scenario.cfg]\n"
                         "  --count N      Number of random crashes (default 1)\n"
                         "  --config FILE  Load scenario config file\n";
            return 0;
        }
    }

    // ── Banner ────────────────────────────────────────────────────────────────
    std::cout << "\n";
    std::cout << "╔══════════════════════════════════════════════════════════╗\n";
    std::cout << "║       Random Crash Simulator  v3.0  (Linux)              ║\n";
    std::cout << "║       Embedded Fault Generator — Automated Pipeline      ║\n";
    std::cout << "╚══════════════════════════════════════════════════════════╝\n\n";

    std::cout << "📌 Configuration:\n";
    std::cout << "   crash_count  : " << cfg.crash_count   << "\n";
    std::cout << "   intensity    : " << cfg.intensity     << "\n";
    std::cout << "   coredump_dir : " << cfg.coredump_dir  << "\n\n";

    // ── Setup coredumps (directed to crash_analyzer_project) ─────────────────
    std::cout << "🔧 Configuring OS kernel coredumps...\n";
    setupCoredumps(cfg.coredump_dir);
    std::cout << "\n";

    // ── Prepare coredump directory ────────────────────────────────────────────
    fs::create_directories(cfg.coredump_dir);

    // ── Run crashes — fork() per crash so the parent loop always continues ──
    int success = 0;
    for (int i = 0; i < cfg.crash_count; ++i) {
        std::cout << "═══════════════════════════════════════════════════════\n";
        std::cout << "🔴 Crash " << (i + 1) << " / " << cfg.crash_count << "\n";

        // Use a varied seed so consecutive crashes pick different categories
        unsigned int seed = static_cast<unsigned int>(
            std::chrono::steady_clock::now().time_since_epoch().count()) + i * 999983u;

        // Determine category in the parent for display purposes
        Simulator probe(seed);
        CrashCategory cat = probe.generateRandomCrash();
        CrashInfo     info = probe.getCrashInfo(cat);
        int sev = getSeverity(cat);

        std::cout << "   📂 Category : " << categoryToString(cat) << "\n";
        std::cout << "   🎲 Seed     : " << seed << "\n";
        std::cout << "   ⚡ Severity : "
                  << (sev==4?"CRITICAL":sev==3?"HIGH":sev==2?"MEDIUM":"LOW") << "\n";
        std::cout << "   📝 Info     : " << info.description << "\n";
        std::cout << "   💡 Hint     : " << info.hint << "\n";

        // Fork: child triggers the real crash and generates the coredump.
        // The parent waits and continues the loop — the pipeline never dies.
        pid_t pid = fork();
        if (pid < 0) {
            std::cerr << "   ⚠️  fork() failed — skipping this crash\n";
            continue;
        }
        if (pid == 0) {
            // ── CHILD: configure and trigger ────────────────────────────
            Simulator sim(seed);
            sim.setRandomMode(false);
            sim.setIntensity(cfg.intensity);
            sim.enableLogging(false);               // keep output clean
            sim.setOutputDir(cfg.coredump_dir);     // coredumps go here
            sim.setCrashCategory(cat);
            sim.triggerCrash(cat);
            _exit(0);                               // if crash was simulated/caught
        }
        // ── PARENT: wait for child ──────────────────────────────────────
        int wstatus = 0;
        waitpid(pid, &wstatus, 0);
        if (WIFSIGNALED(wstatus)) {
            std::cout << "   💥 Coredump generated (signal " << WTERMSIG(wstatus) << ")\n";
        } else {
            std::cout << "   ℹ️  Crash simulated (no real signal — e.g. deadlock/timeout).\n";
        }
        ++success;

        if (i < cfg.crash_count - 1 && cfg.delay_ms > 0) {
            usleep(cfg.delay_ms * 1000);
        }
    }

    std::cout << "\n✅ Simulator done. " << success << "/" << cfg.crash_count
              << " crash(es) simulated.\n";
    std::cout << "📁 Coredumps (if generated): " << cfg.coredump_dir << "\n\n";

    return 0;
}
