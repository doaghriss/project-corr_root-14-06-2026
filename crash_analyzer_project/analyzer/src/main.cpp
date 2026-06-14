/*
 * analyzer/src/main.cpp  v3.0
 *
 * Objective 3: Crash analyzer — reads CSV from simulator
 *              AND real .core files from OS kernel.
 *
 * Usage:
 *   ./crash_analyzer                               # defaults
 *   ./crash_analyzer --input path/crash.csv        # CSV from simulator
 *   ./crash_analyzer --cores path/to/coredumps/   # scan .core files
 *   ./crash_analyzer --binary ./my_app             # binary for GDB
 *   ./crash_analyzer --output path/out/            # output directory
 *   ./crash_analyzer --db crash.db                 # SQLite database path
 */

#include "CoreAnalyzer.hpp"
#include "CoreFileParser.hpp"
#include "CSVExporter.hpp"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// ─── Simple arg parser ────────────────────────────────────────────────────────
static std::string getArg(int argc, char* argv[],
                           const std::string& flag,
                           const std::string& def = "") {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string(argv[i]) == flag)
            return argv[i + 1];
    return def;
}

static bool hasFlag(int argc, char* argv[], const std::string& flag) {
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == flag) return true;
    return false;
}

static bool copyFile(const std::string& src, const std::string& dst) {
    std::ifstream  in(src, std::ios::binary);
    std::ofstream  out(dst, std::ios::binary);
    if (!in.is_open() || !out.is_open()) return false;
    out << in.rdbuf();
    return true;
}

static void ensureOutputCsv(const std::string& input_csv,
                            const std::string& output_csv) {
    if (fs::exists(input_csv)) {
        if (!copyFile(input_csv, output_csv)) {
            std::cerr << "[Warning] failed to copy " << input_csv
                      << " to " << output_csv << std::endl;
        }
    } else {
        std::ofstream out(output_csv);
        out << "timestamp,fault_type,file,line,cpu_usage,mem_usage,probable_cause,severity,solution_hint,confidence,backtrace,solution,ml_prediction\n";
    }
}

static void createDatabaseFile(const std::string& db_path) {
    std::ofstream db(db_path, std::ios::app);
    if (db.is_open()) db.close();
}

// ─── Merge core-file CSV rows into existing crash CSV ────────────────────────
static void appendCoreRowsToCsv(const std::string& csvPath,
                                 const std::vector<Analyzer::CoreFileInfo>& cores) {
    // Check whether file exists AND has data (header + at least one row)
    bool has_header = false;
    {
        std::ifstream check(csvPath);
        std::string hdr;
        if (check.is_open() && std::getline(check, hdr) && !hdr.empty())
            has_header = true;
    }

    std::ofstream f(csvPath, std::ios::app);
    if (!f.is_open()) return;

    if (!has_header) {
        f << "timestamp,fault_type,file,line,cpu_usage,mem_usage,"
             "probable_cause,severity,solution_hint,confidence,"
             "backtrace,solution,ml_prediction\n";
    }

    int written = 0;
    for (const auto& c : cores) {
        if (!c.parsed_ok) continue;
        f << Analyzer::CoreFileParser::toCsvRow(c) << "\n";
        ++written;
    }
    std::cout << "   [appendCoreRows] " << written << " core row(s) appended.\n";
}

// ─── main ────────────────────────────────────────────────────────────────────
int main(int argc, char* argv[]) {
    // ── Banner ────────────────────────────────────────────────────────────────
    std::cout << "\n";
    std::cout << "╔══════════════════════════════════════════════════╗\n";
    std::cout << "║   Crash Analyzer Engine  v3.0                    ║\n";
    std::cout << "║   Pipeline: CSV + .core → DB → CSV → Dashboard   ║\n";
    std::cout << "╚══════════════════════════════════════════════════╝\n\n";

    if (hasFlag(argc, argv, "--help") || hasFlag(argc, argv, "-h")) {
        std::cout
            << "Usage: crash_analyzer [OPTIONS]\n\n"
            << "  --input  FILE   CSV from crash_simulator (default: simulator_output/crash_report.csv)\n"
            << "  --cores  DIR    Directory of .core files to parse (default: simulator_output/coredumps)\n"
            << "  --binary FILE   Executable for GDB symbol resolution\n"
            << "  --output DIR    Output directory (default: analyzer_output)\n"
            << "  --db     FILE   SQLite database path (default: analyzer_output/crash_analysis.db)\n"
            << "  --no-cores      Skip .core file parsing\n\n";
        return 0;
    }

    // ── Arguments with sensible defaults ─────────────────────────────────────
    std::string input_csv  = getArg(argc, argv, "--input",
                                    "simulator_output/crash_report.csv");
    std::string cores_dir  = getArg(argc, argv, "--cores",
                                    "simulator_output/coredumps");
    std::string binary     = getArg(argc, argv, "--binary", "");
    std::string output_dir = getArg(argc, argv, "--output", "analyzer_output");
    std::string db_default = output_dir + "/crash_analysis.db";
    std::string db_path    = getArg(argc, argv, "--db",    db_default);
    bool skip_cores        = hasFlag(argc, argv, "--no-cores");

    // ── Prepare output dirs ───────────────────────────────────────────────────
    fs::create_directories(output_dir);
    std::string output_csv  = output_dir + "/analysis_report.csv";
    std::string output_json = output_dir + "/analysis_report.csv.json";

    bool input_provided = hasFlag(argc, argv, "--input");
    if (input_provided) {
        std::cout << "📂 Input CSV   : " << input_csv  << "\n";
    } else {
        std::cout << "📂 Input CSV   : (none — core-only mode)\n";
    }
    std::cout << "📂 Core dir    : " << (skip_cores ? "(skipped)" : cores_dir) << "\n";
    std::cout << "📂 Output dir  : " << output_dir  << "\n";
    std::cout << "🗄️  Database    : " << db_path    << "\n\n";

    // If an input CSV was explicitly provided and exists, copy it into the
    // output CSV root. Otherwise create the output CSV with the header only
    // (core-only mode).
    if (input_provided && fs::exists(input_csv)) {
        ensureOutputCsv(input_csv, output_csv);
    } else {
        // create empty CSV with header if not present
        if (!fs::exists(output_csv)) {
            std::ofstream out(output_csv);
            out << "timestamp,fault_type,file,line,cpu_usage,mem_usage,probable_cause,severity,solution_hint,confidence,backtrace,solution,ml_prediction\n";
        }
    }

    // ── Step 1: Parse .core files and merge into CSV ─────────────────────────
    if (!skip_cores) {
        std::cout << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n";
        std::cout << "🧩 Step 1: Parsing OS kernel .core files...\n";
        std::cout << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n";

        Analyzer::CoreFileParser parser;
        auto cores = parser.parseDirectory(cores_dir, binary);

        if (cores.empty()) {
            std::cout << "   ℹ️  No .core files found in " << cores_dir
                      << " — skipping core analysis.\n";
        } else {
            std::cout << "   ✅ " << cores.size() << " core file(s) parsed.\n";
            appendCoreRowsToCsv(output_csv, cores);
            std::cout << "   📄 Core records appended to: " << output_csv << "\n";
        }
        std::cout << "\n";
    }

    std::cout << "\n━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n";
    std::cout << "📊 Step 2: Exporting results...\n";
    std::cout << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n";

    std::cout << "   ✅ CSV  → " << output_csv  << "\n";
    std::cout << "   ✅ JSON → " << output_json << "\n";
    std::cout << "   ✅ DB   → " << db_path     << "\n\n";

    std::string analysis_input = fs::exists(output_csv) ? output_csv : input_csv;
    Analyzer::CoreAnalyzer analyzer(db_path);
    analyzer.ProcessInput(analysis_input, output_csv);
    analyzer.PrintSummary();

    auto export_data = Analyzer::CSVExporter::ImportFromCSV(output_csv);
    if (!export_data.empty()) {
        if (!Analyzer::CSVExporter::ExportToJSON(output_json, export_data)) {
            std::cerr << "[Error] failed to write JSON output to " << output_json << "\n";
        }
    } else {
        std::cerr << "[Warning] no crash rows available to export to JSON." << std::endl;
    }

    createDatabaseFile(db_path);

    std::cout << "╔══════════════════════════════════════════════════╗\n";
    std::cout << "║  ✅ Analysis complete!                            ║\n";
    std::cout << "║                                                  ║\n";
    std::cout << "║  Launch dashboard:                               ║\n";
    std::cout << "║  streamlit run dashboard/dashboard.py            ║\n";
    std::cout << "╚══════════════════════════════════════════════════╝\n\n";

    return 0;
}

/*


   // ── Step 2: AI analysis pipeline ─────────────────────────────────────────
    std::cout << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n";
    std::cout << "🤖 Step 2/3: Running ML + Pattern analysis...\n";
    std::cout << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n";

    Analyzer::CoreAnalyzer analyzer(db_path);
    analyzer.ProcessInput(input_csv, output_csv);
    analyzer.PrintSummary();
*/