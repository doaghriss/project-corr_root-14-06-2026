#include "DatabaseManager.hpp"
#include <algorithm>
#include <iostream>
#include <map>
#include <cstring>

namespace Analyzer {

DatabaseManager::DatabaseManager(const std::string& db_path)
    : db_path_(db_path), next_id_(1) {
#if defined(HAVE_SQLITE3)
    db_handle_ = nullptr;
    if (!openDatabase()) {
        std::cerr << "[DatabaseManager] Failed to open SQLite database: " << db_path_ << std::endl;
    }
#else
    (void)db_path;
    db_handle_ = nullptr;
    std::cerr << "[DatabaseManager] SQLite support not available, using in-memory storage only." << std::endl;
#endif
}

DatabaseManager::~DatabaseManager() {
#if defined(HAVE_SQLITE3)
    if (db_handle_) {
        sqlite3_close(db_handle_);
        db_handle_ = nullptr;
    }
#endif
}

bool DatabaseManager::InsertCrashRecord(const CrashRecord& record) {
    std::lock_guard<std::mutex> lock(mutex_);
#if defined(HAVE_SQLITE3)
    if (!db_handle_) return false;

    const char* sql =
        "INSERT INTO crash_records"
        "(timestamp,fault_type,file,line,cpu_usage,mem_usage,probable_cause,severity,solution_hint,confidence,backtrace,proposed_solution,ml_prediction)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?);";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_handle_, sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        std::cerr << "[DatabaseManager] Prepare failed: " << sqlite3_errmsg(db_handle_) << std::endl;
        return false;
    }

    sqlite3_bind_text(stmt, 1, record.timestamp.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, record.fault_type.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, record.file.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, record.line);
    sqlite3_bind_double(stmt, 5, record.cpu_usage);
    sqlite3_bind_double(stmt, 6, record.mem_usage);
    sqlite3_bind_text(stmt, 7, record.probable_cause.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 8, record.severity.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 9, record.solution_hint.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 10, record.confidence);
    sqlite3_bind_text(stmt, 11, record.backtrace.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 12, record.proposed_solution.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 13, record.ml_prediction.c_str(), -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        std::cerr << "[DatabaseManager] Insert failed: " << sqlite3_errmsg(db_handle_) << std::endl;
        return false;
    }
#else
    (void)record;
#endif

    CrashRecord rec = record;
    rec.id = next_id_++;
    records_.push_back(rec);
    return true;
}

std::vector<CrashRecord> DatabaseManager::GetAllRecords() {
    std::lock_guard<std::mutex> lock(mutex_);
    return records_;
}

std::vector<CrashRecord> DatabaseManager::GetRecordsBySeverity(const std::string& severity) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<CrashRecord> filtered;
    std::copy_if(records_.begin(), records_.end(), std::back_inserter(filtered),
                 [&severity](const CrashRecord& rec) { return rec.severity == severity; });
    return filtered;
}

bool DatabaseManager::ClearAllRecords() {
    std::lock_guard<std::mutex> lock(mutex_);
    records_.clear();
    next_id_ = 1;
    return true;
}

int DatabaseManager::GetTotalCrashCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return records_.size();
}

std::vector<std::pair<std::string, int>> DatabaseManager::GetCrashTypeDistribution() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::map<std::string, int> distribution;
    for (const auto& record : records_) {
        distribution[record.fault_type]++;
    }

    std::vector<std::pair<std::string, int>> result;
    for (const auto& pair : distribution) {
        result.push_back(pair);
    }
    return result;
}

double DatabaseManager::GetAverageConfidence() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (records_.empty()) return 0.0;

    double sum = 0.0;
    for (const auto& record : records_) {
        sum += record.confidence;
    }
    return sum / records_.size();
}

bool DatabaseManager::openDatabase() {
#if defined(HAVE_SQLITE3)
    int rc = sqlite3_open(db_path_.c_str(), &db_handle_);
    if (rc != SQLITE_OK) {
        std::cerr << "[DatabaseManager] sqlite3_open failed: " << sqlite3_errmsg(db_handle_) << std::endl;
        return false;
    }
    return createSchema();
#else
    return false;
#endif
}

bool DatabaseManager::createSchema() {
#if defined(HAVE_SQLITE3)
    if (!db_handle_) return false;

    const char* sql =
        "CREATE TABLE IF NOT EXISTS crash_records ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "timestamp TEXT,"
        "fault_type TEXT,"
        "file TEXT,"
        "line INTEGER,"
        "cpu_usage REAL,"
        "mem_usage REAL,"
        "probable_cause TEXT,"
        "severity TEXT,"
        "solution_hint TEXT,"
        "confidence REAL,"
        "backtrace TEXT,"
        "proposed_solution TEXT,"
        "ml_prediction TEXT"
        ");";

    char* err_msg = nullptr;
    int rc = sqlite3_exec(db_handle_, sql, nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK) {
        std::cerr << "[DatabaseManager] createSchema failed: " << (err_msg ? err_msg : "unknown") << std::endl;
        if (err_msg) sqlite3_free(err_msg);
        return false;
    }
    return true;
#else
    return true;
#endif
}

} // namespace Analyzer