#pragma once
#if defined(HAVE_SQLITE3)
#include <sqlite3.h>
#endif
#include <string>
#include <vector>
#include <memory>
#include <mutex>

namespace Analyzer {

struct CrashRecord {
    int id;
    std::string timestamp;
    std::string fault_type;
    std::string file;
    int line;
    double cpu_usage;
    double mem_usage;
    std::string probable_cause;
    std::string severity;
    std::string solution_hint;
    double confidence;
    std::string backtrace;
    std::string proposed_solution;
    std::string ml_prediction;
};

class DatabaseManager {
public:
    DatabaseManager(const std::string& db_path = ":memory:");
    ~DatabaseManager();

    // Database operations
    bool InitializeDatabase() { return true; } // Always succeeds for in-memory
    bool InsertCrashRecord(const CrashRecord& record);
    std::vector<CrashRecord> GetAllRecords();
    std::vector<CrashRecord> GetRecordsBySeverity(const std::string& severity);
    bool ClearAllRecords();

    // Statistics
    int GetTotalCrashCount() const;
    std::vector<std::pair<std::string, int>> GetCrashTypeDistribution() const;
    double GetAverageConfidence() const;

private:
    bool openDatabase();
    bool createSchema();

    std::vector<CrashRecord> records_;
    mutable std::mutex mutex_;
    std::string db_path_;
#if defined(HAVE_SQLITE3)
    sqlite3* db_handle_;
#else
    void* db_handle_;
#endif
    int next_id_;
};

} // namespace Analyzer