#include "PatternMatcher.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace Analyzer {

std::vector<CrashSignature> PatternMatcher::embedded_patterns_;
bool PatternMatcher::patterns_loaded_ = false;

std::string to_lower(const std::string& str) {
    std::string res = str;
    std::transform(res.begin(), res.end(), res.begin(), ::tolower);
    return res;
}

bool contains_any(const std::string& haystack, const std::vector<std::string>& needles) {
    std::string lower = to_lower(haystack);
    for (const auto& n : needles) {
        if (n.empty()) continue;
        if (lower.find(to_lower(n)) != std::string::npos) return true;
    }
    return false;
}

static std::vector<std::string> splitPatternKeywords(const std::string& pattern) {
    std::vector<std::string> keywords;
    std::string token;
    std::istringstream iss(pattern);
    while (std::getline(iss, token, '/')) {
        if (!token.empty()) keywords.push_back(token);
    }
    return keywords;
}

void PatternMatcher::LoadEmbeddedPatterns() {
    if (patterns_loaded_) return;
    
    // ═══════════════════════════════════════════════════════════════
    // UNIVERSAL PATTERNS - Work with ANY Linux application
    // ═══════════════════════════════════════════════════════════════
    
    // ── SIGSEGV (Signal 11) - Segmentation Fault ──
    embedded_patterns_.push_back({
        "SIGSEGV", 
        "Segmentation fault - Invalid memory access",
        "The program attempted to access a memory location it doesn't own.",
        {
            "Check for null pointer dereferences",
            "Validate array bounds before access",
            "Use smart pointers (std::unique_ptr, std::shared_ptr)",
            "Enable AddressSanitizer: -fsanitize=address",
            "Check for use-after-free bugs"
        },
        4, 0.95, "Memory"
    });
    
    // ── SIGABRT (Signal 6) - Abort ──
    embedded_patterns_.push_back({
        "SIGABRT",
        "Program aborted - Assertion failure or explicit abort()",
        "The program detected a critical error and terminated itself.",
        {
            "Check assert() conditions and fix the root cause",
            "Review error handling logic",
            "Check for failed invariants or preconditions",
            "Examine abort() calls in the codebase",
            "Use gdb to inspect the state at abort time"
        },
        3, 0.90, "Logic"
    });
    
    // ── SIGFPE (Signal 8) - Floating Point Exception ──
    embedded_patterns_.push_back({
        "SIGFPE",
        "Arithmetic exception - Division by zero or overflow",
        "An illegal arithmetic operation was performed.",
        {
            "Check all divisors before division operations",
            "Validate input ranges for mathematical functions",
            "Use floating-point instead of integer division when appropriate",
            "Implement overflow checks for large calculations",
            "Add assertions for mathematical preconditions"
        },
        3, 0.92, "Logic"
    });
    
    // ── SIGILL (Signal 4) - Illegal Instruction ──
    embedded_patterns_.push_back({
        "SIGILL",
        "Illegal instruction - Invalid CPU opcode",
        "The program attempted to execute an invalid CPU instruction.",
        {
            "Check for corrupted code or binary mismatch",
            "Verify CPU architecture compatibility (x86 vs ARM)",
            "Check for inline assembly errors",
            "Recompile with correct target architecture flags",
            "Check for buffer overflows that corrupt code"
        },
        4, 0.88, "System"
    });
    
    // ── SIGBUS (Signal 7) - Bus Error ──
    embedded_patterns_.push_back({
        "SIGBUS",
        "Bus error - Misaligned memory access or hardware fault",
        "The program attempted an invalid memory access at the hardware level.",
        {
            "Check pointer alignment (especially on ARM architectures)",
            "Verify mmap() usage and shared memory access",
            "Check for hardware issues (RAM, cache)",
            "Ensure proper memory alignment for data structures",
            "Review hardware-specific code paths"
        },
        4, 0.85, "System"
    });
    
    // ── SIGKILL (Signal 9) - Kill ──
    embedded_patterns_.push_back({
        "SIGKILL",
        "Process killed - OOM killer or external termination",
        "The process was forcibly terminated by the system or user.",
        {
            "Check system logs: dmesg | grep -i oom",
            "Monitor memory usage - process may be leaking memory",
            "Check for out-of-memory (OOM) killer activity",
            "Review resource limits (ulimit)",
            "Implement memory usage monitoring"
        },
        3, 0.80, "System"
    });
    
    // ── SIGTRAP (Signal 5) - Trace/Breakpoint ──
    embedded_patterns_.push_back({
        "SIGTRAP",
        "Trace/breakpoint trap - Debugger or __builtin_trap()",
        "The program hit a breakpoint or debugging trap.",
        {
            "Check for __builtin_trap() or __debugbreak() calls",
            "Verify debugger attachment",
            "Check for intentional crash points in code",
            "Review debugging macros and assertions"
        },
        2, 0.75, "Debug"
    });
    
    // ── SIGTERM (Signal 15) - Termination ──
    embedded_patterns_.push_back({
        "SIGTERM",
        "Termination signal - Graceful shutdown requested",
        "The process received a termination request.",
        {
            "Implement proper signal handlers for SIGTERM",
            "Ensure graceful shutdown procedures",
            "Check for cleanup code in signal handlers",
            "Review process lifecycle management"
        },
        1, 0.70, "System"
    });
    
    // ── SIGPIPE (Signal 13) - Broken Pipe ──
    embedded_patterns_.push_back({
        "SIGPIPE",
        "Broken pipe - Write to closed pipe/socket",
        "The program attempted to write to a closed pipe or socket.",
        {
            "Check if peer process has terminated",
            "Implement proper error handling for write() calls",
            "Use signal handlers or ignore SIGPIPE: signal(SIGPIPE, SIG_IGN)",
            "Check socket/pipe status before writing",
            "Implement reconnection logic for network operations"
        },
        2, 0.85, "IO"
    });
    
    // ── Stack Overflow Detection ──
    embedded_patterns_.push_back({
        "StackOverflow",
        "Stack overflow - Excessive recursion or large stack allocation",
        "The program exhausted its stack space.",
        {
            "Convert recursive algorithms to iterative versions",
            "Increase stack size: ulimit -s unlimited",
            "Move large local variables to heap allocation",
            "Check for infinite recursion",
            "Use tail recursion optimization where possible"
        },
        4, 0.90, "Memory"
    });
    
    // ── Heap Corruption Detection ──
    embedded_patterns_.push_back({
        "HeapCorrupt",
        "Heap corruption - Memory management error",
        "The heap memory structure has been corrupted.",
        {
            "Use AddressSanitizer: -fsanitize=address",
            "Check for buffer overflows in heap allocations",
            "Verify proper use of malloc/free and new/delete",
            "Check for double-free bugs",
            "Use Valgrind: valgrind --tool=memcheck ./program"
        },
        4, 0.93, "Memory"
    });
    
    // ── Deadlock Detection ──
    embedded_patterns_.push_back({
        "Deadlock",
        "Thread deadlock - Circular lock dependency",
        "Multiple threads are waiting for each other indefinitely.",
        {
            "Use std::scoped_lock for multiple mutexes",
            "Implement lock ordering discipline",
            "Add timeouts to lock operations",
            "Use lock-free data structures where possible",
            "Implement deadlock detection algorithms"
        },
        3, 0.80, "Concurrency"
    });
    
    // ── Generic patterns for common keywords in backtrace ──
    embedded_patterns_.push_back({
        "NullPtr",
        "Null pointer dereference detected",
        "The program attempted to access memory through a null pointer.",
        {
            "Add null checks before pointer dereference",
            "Use std::optional for nullable values",
            "Initialize all pointers at declaration",
            "Use smart pointers instead of raw pointers"
        },
        4, 0.95, "Memory"
    });
    
    embedded_patterns_.push_back({
        "DivZero",
        "Division by zero detected",
        "The program attempted to divide by zero.",
        {
            "Add explicit checks for zero divisors",
            "Validate all mathematical inputs",
            "Use assertions for mathematical preconditions"
        },
        3, 0.95, "Logic"
    });
    
    patterns_loaded_ = true;
}





std::vector<CrashSignature> PatternMatcher::Analyze(const std::string& crash_desc,
                                                    const std::string& call_stack,
                                                    double cpu_usage, double mem_usage) {
    LoadEmbeddedPatterns();
    std::vector<CrashSignature> results;
    std::string combined = to_lower(crash_desc + " " + call_stack);

    for (const auto& pattern : embedded_patterns_) {
        auto keywords = splitPatternKeywords(pattern.pattern);
        if (contains_any(combined, keywords)) {
            CrashSignature result = pattern;

            // Adjust confidence based on system metrics
            if (mem_usage > 90.0 && pattern.risk_category == "Memory") {
                result.probable_cause += " [Memory Exhaustion Critical]";
                result.confidence = std::min(1.0, result.confidence + 0.08);
            }
            if (cpu_usage > 85.0 && pattern.risk_category == "System") {
                result.probable_cause += " [High System Load]";
                result.confidence = std::min(1.0, result.confidence + 0.05);
            }

            results.push_back(result);
        }
    }

    if (results.empty()) {
        results.push_back({
            "Unknown", "No specific pattern matched - requires manual analysis",
            "Use GDB: `gdb ./app core` -> `bt` -> `info registers`. Check system logs and dmesg.",
            {"Manual debugging required", "Check system logs", "Use core dump analysis", "Review recent code changes"},
            1, 0.30, "Unknown"
        });
    }

    return results;
}

AnalysisResult PatternMatcher::DetailedAnalysis(const std::string& crash_desc,
                                               const std::string& call_stack,
                                               const std::string& backtrace,
                                               double cpu_usage, double mem_usage) {
    AnalysisResult result;
    auto signatures = Analyze(crash_desc, call_stack, cpu_usage, mem_usage);

    if (!signatures.empty()) {
        result.signature = signatures[0]; // Use the highest confidence match

        // Generate detailed analysis
        std::ostringstream analysis;
        analysis << "Crash Analysis Report\n";
        analysis << "===================\n\n";
        analysis << "Primary Cause: " << result.signature.probable_cause << "\n";
        analysis << "Severity: " << SeverityToString(result.signature.severity) << "\n";
        analysis << "Confidence: " << ConfidenceToString(result.signature.confidence) << "\n";
        analysis << "Risk Category: " << result.signature.risk_category << "\n\n";

        analysis << "System Context:\n";
        analysis << "- CPU Usage: " << cpu_usage << "%\n";
        analysis << "- Memory Usage: " << mem_usage << "%\n";
        analysis << "- Call Stack Depth: " << std::count(call_stack.begin(), call_stack.end(), '\n') << " frames\n\n";

        result.detailed_analysis = analysis.str();

        // Generate recommended actions
        result.recommended_actions = result.signature.proposed_solutions;

        // Embedded system considerations
        result.embedded_system_considerations = AssessEmbeddedImpact(result.signature.pattern);
    }

    return result;
}

std::string PatternMatcher::SeverityToString(int s) {
    switch(s) {
        case 4: return "CRITICAL";
        case 3: return "HIGH";
        case 2: return "MEDIUM";
        default: return "LOW";
    }
}

std::string PatternMatcher::ConfidenceToString(double c) {
    std::ostringstream oss;
    oss << (c * 100.0) << "%";
    return oss.str();
}

std::vector<std::string> PatternMatcher::GetEmbeddedSolutions(const std::string& crash_type) {
    LoadEmbeddedPatterns();

    for (const auto& pattern : embedded_patterns_) {
        if (pattern.pattern.find(crash_type) != std::string::npos) {
            return pattern.proposed_solutions;
        }
    }

    return {"Implement comprehensive error handling", "Add system monitoring", "Use watchdog timers"};
}

std::string PatternMatcher::AssessEmbeddedImpact(const std::string& crash_type) {
    if (crash_type.find("Memory") != std::string::npos || crash_type.find("Heap") != std::string::npos) {
        return "High impact on embedded systems: Memory corruption can cause system-wide instability. "
               "Consider using memory-protected regions or external watchdog for recovery.";
    } else if (crash_type.find("Stack") != std::string::npos) {
        return "Critical for embedded systems: Limited stack space. "
               "Monitor stack usage and implement stack overflow protection.";
    } else if (crash_type.find("Deadlock") != std::string::npos) {
        return "System-level impact: Thread deadlocks can freeze the entire system. "
               "Implement priority inheritance and deadlock detection mechanisms.";
    }

    return "Standard embedded considerations: Implement graceful error recovery and system monitoring.";
}

} // namespace Analyzer