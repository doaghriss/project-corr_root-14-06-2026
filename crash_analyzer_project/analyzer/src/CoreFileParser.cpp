/*
 * CoreFileParser.cpp
 * Objective 2+3: Parse real Linux .core files using GDB in batch mode.
 * Extracts: signal, backtrace, registers, top frame, thread list.
 */

#include "CoreFileParser.hpp"
#include <algorithm>
#include <iostream>
#include <fstream>
#include <sstream>
#include <regex>
#include <cstdio>
#include <array>
#include <stdexcept>
#include <filesystem>
#include <chrono>
#include <iomanip>
#include <ctime>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <DbgHelp.h>
#pragma comment(lib, "Dbghelp.lib")
#endif

namespace fs = std::filesystem;
namespace Analyzer {

// ─── Run GDB non-interactively ─────────────────────────────────────────────
std::string CoreFileParser::runGdb(const std::string& core_path,
                                   const std::string& binary,
                                   const std::string& commands) const {
    // Build GDB batch command
    std::string cmd = "gdb --batch --quiet";
    if (!binary.empty()) {
        if (fs::exists(binary)) {
            cmd += " \"" + binary + "\"";
        } else {
            std::cerr << "[CoreFileParser] Warning: binary path not found: " << binary << "\n";
        }
    }
#ifdef PLATFORM_LINUX
    else {
        cmd += " /proc/self/exe";   // fallback — gives at least signal info
    }
#endif

    cmd += " \"" + core_path + "\"";

    // Build -ex chain
    std::istringstream ss(commands);
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty())
            cmd += " -ex \"" + line + "\"";
    }
    cmd += " 2>&1";

    // Execute and capture output
    std::array<char, 4096> buf{};
    std::string result;
#ifdef _WIN32
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    FILE* pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) return "[ERROR] popen failed";
    while (fgets(buf.data(), static_cast<int>(buf.size()), pipe))
        result += buf.data();
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return result;
}

// ─── Try to detect associated binary from core file metadata ──────────────
std::string CoreFileParser::detectBinary(const std::string& core_path) {
    std::string cmd = "file \"" + core_path + "\" 2>&1";
#ifdef _WIN32
    FILE* p = _popen(cmd.c_str(), "r");
#else
    FILE* p = popen(cmd.c_str(), "r");
#endif
    if (!p) return "";
    char buf[512];
    std::string out;
    while (fgets(buf, sizeof(buf), p)) out += buf;
#ifdef _WIN32
    _pclose(p);
#else
    pclose(p);
#endif

    std::regex re_exec(R"(execfn:\s*'([^']+)')");
    std::regex re_from(R"(from '([^']+)')");
    std::smatch m;
    std::string candidate;
    if (std::regex_search(out, m, re_exec)) {
        candidate = m[1].str();
    } else if (std::regex_search(out, m, re_from)) {
        candidate = m[1].str();
    }

    if (candidate.empty())
        return "";

    fs::path candidate_path(candidate);
    if (candidate_path.is_absolute()) {
        if (fs::exists(candidate_path))
            return candidate_path.string();
        return "";
    }

    if (fs::exists(candidate_path))
        return candidate_path.string();

    fs::path core_dir = fs::path(core_path).parent_path();
    if (fs::exists(core_dir / candidate_path))
        return (core_dir / candidate_path).string();

    auto findBinary = [&](const std::string& name) -> std::string {
        std::vector<fs::path> search_roots = {
            fs::current_path(),
            fs::current_path().parent_path(),
            core_dir,
            core_dir.parent_path()
        };
        std::error_code ec;
        for (auto& root : search_roots) {
            if (!fs::exists(root, ec)) continue;
            for (auto& entry : fs::recursive_directory_iterator(root, ec)) {
                if (ec) break;
                if (!entry.is_regular_file()) continue;
                if (entry.path().filename() == name) {
                    return entry.path().string();
                }
            }
        }
        return "";
    };

    std::string binary_name = candidate_path.filename().string();
    if (!binary_name.empty()) {
        std::string found = findBinary(binary_name);
        if (!found.empty())
            return found;
    }

    return "";
}

// ─── Parse GDB output into CoreFileInfo ────────────────────────────────────
CoreFileInfo CoreFileParser::parseGdbOutput(const std::string& gdb_out,
                                             const std::string& core_path) const {
    CoreFileInfo info;
    info.core_path  = core_path;
    info.raw_backtrace = gdb_out;

    // ── Signal detection ────────────────────────────────────────────────────
    {
        std::vector<std::regex> re_list = {
            std::regex(R"(Program terminated with signal\s+(SIG\w+),)", std::regex::icase),
            std::regex(R"(Program received signal\s+(SIG\w+),)", std::regex::icase),
            std::regex(R"(Received signal\s+(SIG\w+))", std::regex::icase),
            std::regex(R"(signal\s+(SIG\w+),)", std::regex::icase),
            std::regex(R"(Signal\s+\d+\s+\((SIG\w+)\))", std::regex::icase),
            std::regex(R"((SIG\w+)\s+.*exception)", std::regex::icase)
        };
        std::smatch m;
        for (auto& re : re_list) {
            if (std::regex_search(gdb_out, m, re)) {
                info.crash_signal = m[1].str();
                break;
            }
        }

        if (info.crash_signal.empty()) {
            std::string lower_out = gdb_out;
            std::transform(lower_out.begin(), lower_out.end(), lower_out.begin(), ::tolower);
            if (lower_out.find("segmentation fault") != std::string::npos)
                info.crash_signal = "SIGSEGV";
            else if (lower_out.find("floating point exception") != std::string::npos)
                info.crash_signal = "SIGFPE";
            else if (lower_out.find("illegal instruction") != std::string::npos)
                info.crash_signal = "SIGILL";
            else if (lower_out.find("bus error") != std::string::npos)
                info.crash_signal = "SIGBUS";
            else if (lower_out.find("abort") != std::string::npos)
                info.crash_signal = "SIGABRT";
        }

        static const std::map<std::string,int> sig_map = {
            {"SIGSEGV",11},{"SIGABRT",6},{"SIGFPE",8},
            {"SIGILL",4},{"SIGBUS",7},{"SIGKILL",9},
            {"SIGTRAP",5},{"SIGTERM",15},{"SIGHUP",1},{"SIGINT",2}
        };
        if (!info.crash_signal.empty()) {
            auto it = sig_map.find(info.crash_signal);
            if (it != sig_map.end()) info.signal_number = it->second;
        }
    }

    // ── Fault address ───────────────────────────────────────────────────────
    {
        std::regex re(R"(Address\s+(0x[0-9a-fA-F]+))");
        std::smatch m;
        if (std::regex_search(gdb_out, m, re))
            info.fault_address = m[1].str();
    }

    // ── Parse backtrace frames ──────────────────────────────────────────────
    // GDB format: "#0  0x00007f... in function_name (args) at file.cpp:42"
    {
        std::regex re(R"(#(\d+)\s+(0x[0-9a-fA-F]+)\s+in\s+(\S+)\s*(?:\([^)]*\))?\s*(?:at\s+([^:]+):(\d+))?)");
        std::sregex_iterator it(gdb_out.begin(), gdb_out.end(), re);
        std::sregex_iterator end;
        ThreadInfo main_thread;
        main_thread.thread_id = 0;
        for (; it != end; ++it) {
            CoreFrame f;
            f.frame_no  = std::stoi((*it)[1].str());
            f.address   = (*it)[2].str();
            f.function  = (*it)[3].str();
            f.file      = (*it)[4].matched ? (*it)[4].str() : "";
            f.line      = (*it)[5].matched ? std::stoi((*it)[5].str()) : 0;
            main_thread.frames.push_back(f);
        }
        if (!main_thread.frames.empty()) {
            info.threads.push_back(main_thread);
            info.top_function = main_thread.frames[0].function;
            info.top_file     = main_thread.frames[0].file;
            info.top_line     = main_thread.frames[0].line;
        }
    }

    // ── Registers (info registers output) ──────────────────────────────────
    // Format: "rax            0x0      0"
    {
        std::regex re(R"((\w+)\s+(0x[0-9a-fA-F]+))");
        std::sregex_iterator it(gdb_out.begin(), gdb_out.end(), re);
        std::sregex_iterator end;
        for (; it != end; ++it)
            info.registers[(*it)[1].str()] = (*it)[2].str();
    }

    // ── Timestamp from file mtime ────────────────────────────────────────────
    {
        std::error_code ec;
        auto ftime = fs::last_write_time(core_path, ec);
        if (!ec) {
            auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                ftime - fs::file_time_type::clock::now() +
                std::chrono::system_clock::now());
            std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
            std::ostringstream ts;
            ts << std::put_time(std::localtime(&tt), "%Y-%m-%dT%H:%M:%S");
            info.timestamp = ts.str();
        }
    }

    info.parsed_ok = !info.crash_signal.empty() || !info.threads.empty();
    if (!info.parsed_ok) {
        if (gdb_out.find("not in executable format") != std::string::npos ||
            gdb_out.find("Could not read") != std::string::npos) {
            info.parse_error = "Core file not usable without the original executable or debug symbols";
        } else {
            info.parse_error = "GDB could not extract signal or backtrace";
        }
    }

    return info;
}

// ─── Public: parse one core file ───────────────────────────────────────────
CoreFileInfo CoreFileParser::parse(const std::string& core_path,
                                   const std::string& binary) const {
    if (!fs::exists(core_path)) {
        CoreFileInfo bad;//error object
        bad.core_path   = core_path;
        bad.parse_error = "File not found: " + core_path;
        return bad;
    }

    std::string bin = binary;
    if (bin.empty()) bin = detectBinary(core_path);

#ifdef _WIN32
    // If this is a Windows minidump (.dmp), parse it using DbgHelp
    try {
        fs::path p(core_path);
        std::string ext = p.extension().string();
        if (!ext.empty()) {
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".dmp") {
                CoreFileInfo mdinfo;
                mdinfo.core_path = core_path;

                HANDLE hFile = CreateFileA(core_path.c_str(), GENERIC_READ,
                                           FILE_SHARE_READ, NULL,
                                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
                if (hFile == INVALID_HANDLE_VALUE) {
                    mdinfo.parse_error = "Cannot open dump file";
                    return mdinfo;
                }
                HANDLE hMap = CreateFileMappingA(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
                if (!hMap) { CloseHandle(hFile); mdinfo.parse_error = "CreateFileMapping failed"; return mdinfo; }
                PVOID base = MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
                if (!base) { CloseHandle(hMap); CloseHandle(hFile); mdinfo.parse_error = "MapViewOfFile failed"; return mdinfo; }

                PMINIDUMP_DIRECTORY pDir = nullptr;
                PVOID pStream = nullptr;
                ULONG streamSize = 0;
                if (MiniDumpReadDumpStream(base, ExceptionStream, &pDir, &pStream, &streamSize) && pStream) {
                    PMINIDUMP_EXCEPTION_STREAM pEx = (PMINIDUMP_EXCEPTION_STREAM)pStream;
                    DWORD code = pEx->ExceptionRecord.ExceptionCode;
                    ULONG64 addr = (ULONG64)(uintptr_t)pEx->ExceptionRecord.ExceptionAddress;
                    char buf[256];
                    sprintf_s(buf, sizeof(buf), "ExceptionCode=0x%08x at 0x%llx", code, (unsigned long long)addr);
                    mdinfo.raw_backtrace = buf;

                    if (code == 0xC0000005) mdinfo.crash_signal = "SIGSEGV";
                    else if (code == 0xC0000094 || code == 0xC0000095) mdinfo.crash_signal = "SIGFPE";
                    else if (code == 0xC000001D) mdinfo.crash_signal = "SIGILL";
                    else mdinfo.crash_signal = "EXC_UNKNOWN";

                    std::ostringstream oss;
                    oss << std::hex << "0x" << addr;
                    mdinfo.fault_address = oss.str();

                    auto ftime = fs::last_write_time(core_path);
                    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                        ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
                    std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
                    std::ostringstream ts; ts << std::put_time(std::localtime(&tt), "%Y-%m-%dT%H:%M:%S");
                    mdinfo.timestamp = ts.str();

                    mdinfo.parsed_ok = true;
                } else {
                    mdinfo.parse_error = "MiniDumpReadDumpStream failed or no exception stream";
                }

                if (base) UnmapViewOfFile(base);
                CloseHandle(hMap);
                CloseHandle(hFile);
                return mdinfo;
            }
        }
    } catch (...) {
        // fallthrough to gdb path
    }
#endif

    // GDB commands to run
    std::string cmds =
        "set pagination off\n"
        "info signal\n"
        "bt full\n"
        "info registers\n"
        "thread apply all bt\n";

    std::string gdb_out = runGdb(core_path, bin, cmds);
    std::cout << "   [CoreFileParser] GDB output (" << gdb_out.size()
              << " bytes) for " << fs::path(core_path).filename().string() << "\n";

    CoreFileInfo parsed = parseGdbOutput(gdb_out, core_path);
    parsed.binary_path = bin;
    if (!parsed.parse_error.empty()) {
        parsed.parse_error = parsed.parse_error + " | binary: " + (bin.empty() ? "(none)" : bin);
    } else if (parsed.crash_signal.empty() && parsed.threads.empty()) {
        parsed.parse_error = "GDB could not extract signal or backtrace";
    }
    return parsed;
}

// ─── Public: scan directory for core files ─────────────────────────────────
std::vector<CoreFileInfo> CoreFileParser::parseDirectory(const std::string& dir,
                                                          const std::string& binary) const {
    std::vector<CoreFileInfo> results;
    std::error_code ec;
    if (!fs::exists(dir, ec)) {
        std::cerr << "[CoreFileParser] Directory not found: " << dir << "\n";
        return results;
    }

    for (auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        std::string name = entry.path().filename().string();
        // Match: core, core.*, *.core, core.<exe>.<pid>.<ts>
        bool is_core = (name == "core") ||
                   (name.substr(0, 5) == "core.") ||
                   (name.size() > 5 && name.substr(name.size()-5) == ".core");
    #ifdef _WIN32
        // Also accept Windows minidumps
        if (!is_core) {
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            if (lower.size() > 4 && lower.substr(lower.size()-4) == ".dmp") is_core = true;
        }
    #endif
        if (!is_core) continue;

        std::cout << "🔍 Parsing core file: " << entry.path().string() << "\n";
        auto info = parse(entry.path().string(), binary);
        results.push_back(info);
    }

    std::cout << "[CoreFileParser] Parsed " << results.size()
              << " core file(s) in " << dir << "\n";
    return results;
}

// ─── Convert to CSV row (matches CrashData layout) ─────────────────────────
std::string CoreFileParser::toCsvRow(const CoreFileInfo& info) {
    // Escape quotes and strip control chars
    auto esc = [](const std::string& s) -> std::string {
        std::string r;
        for (char c : s) {
            if (c == '"')  { r += "\"\""; }
            else if (c == '\n' || c == '\r') { r += ' '; }
            else           { r += c; }
        }
        return r;
    };
    // Backtrace: strip newlines, limit to 300 chars
    std::string bt_safe = esc(
        info.raw_backtrace.size() > 400
            ? info.raw_backtrace.substr(0, 400)
            : info.raw_backtrace
    );

    std::string signal = info.crash_signal.empty() ? "UNKNOWN" : info.crash_signal;
    std::string func   = info.top_function.empty() ? "unknown_function" : info.top_function;
    std::string ts     = info.timestamp.empty() ? "1970-01-01 00:00:00" : info.timestamp;
    std::string bin    = info.binary_path.empty() ? "(unknown binary)" : info.binary_path;
    std::string fault_file = info.top_file.empty() ? info.core_path : info.top_file;

    std::string severity = "UNKNOWN";
    if (signal == "SIGSEGV" || signal == "SIGABRT" || signal == "SIGBUS")
        severity = "CRITICAL";
    else if (signal == "SIGFPE" || signal == "SIGILL")
        severity = "HIGH";
    else if (signal == "SIGHUP" || signal == "SIGINT")
        severity = "MEDIUM";

    std::string probable_cause = info.parse_error.empty()
        ? "Core dump: crash at " + func
        : info.parse_error;

    std::string solution_hint = info.parse_error.empty()
        ? "gdb " + esc(bin) + " " + esc(info.core_path)
        : "Fix core analyzer configuration, check executable path: " + esc(bin);

    // Columns MUST match ImportFromCSV order:
    // timestamp, fault_type, file, line, cpu_usage, mem_usage,
    // probable_cause, severity, solution_hint, confidence,
    // backtrace, solution, ml_prediction
    std::ostringstream row;
    row << "\"" << esc(ts)                                      << "\","
        << "\"" << esc(signal)                                  << "\","
        << "\"" << esc(fault_file)                             << "\"," 
        << info.top_line                                        << "," 
        << "0," 
        << "0," 
        << "\"" << esc(probable_cause)                         << "\"," 
        << "\"" << esc(severity)                               << "\"," 
        << "\"" << esc(solution_hint)                          << "\"," 
        << "0.90,"
        << "\"" << bt_safe                                      << "\","
        << "\"Recompile with -g then: crash_analyzer --cores .\","
        << "\"En attente d'analyse CoreAnalyzer\"";
    return row.str();
}

} // namespace Analyzer
