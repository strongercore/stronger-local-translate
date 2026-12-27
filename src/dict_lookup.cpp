#include "dict_lookup.h"
#include <sqlite3.h>
#include <mutex>
#include <algorithm>
#include <cctype>

static sqlite3* g_db = nullptr;
static std::mutex g_db_mtx;

bool init_dict_db(const std::string& db_path) {
    std::lock_guard<std::mutex> lk(g_db_mtx);
    if (g_db) {
        sqlite3_close(g_db);
        g_db = nullptr;
    }
    if (sqlite3_open_v2(db_path.c_str(), &g_db,
                        SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (g_db) { sqlite3_close(g_db); g_db = nullptr; }
        return false;
    }
    return true;
}

void close_dict_db() {
    std::lock_guard<std::mutex> lk(g_db_mtx);
    if (g_db) {
        sqlite3_close(g_db);
        g_db = nullptr;
    }
}

static std::string replace_literal_nl(std::string s) {
    size_t pos = 0;
    while ((pos = s.find("\\n", pos)) != std::string::npos) {
        s.replace(pos, 2, "\n");
        pos += 1;
    }
    return s;
}

static std::string to_lower_str(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c){ return (char)std::tolower(c); });
    return s;
}

// 精确查 dict 表
static bool query_dict_exact(const std::string& wl,
                             std::string& phonetic,
                             std::string& translation) {
    const char* sql =
        "SELECT phonetic, translation FROM dict "
        "WHERE word_lower = ? LIMIT 1;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, wl.c_str(), -1, SQLITE_TRANSIENT);
    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* p = sqlite3_column_text(stmt, 0);
        const unsigned char* t = sqlite3_column_text(stmt, 1);
        phonetic = p ? (const char*)p : "";
        translation = t ? (const char*)t : "";
        found = true;
    }
    sqlite3_finalize(stmt);
    return found;
}

// 查 lemma 表拿原形
static std::string query_lemma_base(const std::string& inflected) {
    const char* sql =
        "SELECT base_word FROM lemma WHERE inflected = ? LIMIT 1;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return "";

    sqlite3_bind_text(stmt, 1, inflected.c_str(), -1, SQLITE_TRANSIENT);
    std::string base;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* b = sqlite3_column_text(stmt, 0);
        if (b) base = (const char*)b;
    }
    sqlite3_finalize(stmt);
    return base;
}

std::string lookup_dict_word(const std::string& word) {
    if (word.empty()) return "";
    std::string wl = to_lower_str(word);

    std::lock_guard<std::mutex> lk(g_db_mtx);
    if (!g_db) return "";

    std::string phonetic, translation;
    bool found = query_dict_exact(wl, phonetic, translation);
    std::string base_note;

    // 没命中则查 lemma 找原形
    if (!found) {
        std::string base = query_lemma_base(wl);
        if (!base.empty() && base != wl) {
            if (query_dict_exact(base, phonetic, translation)) {
                found = true;
                base_note = "\n(原形: " + base + ")";
            }
        }
    }

    // 还没命中，尝试去掉前导单引号再查
    if (!found && !wl.empty() && wl[0] == '\'') {
        std::string w2 = wl.substr(1);
        if (!w2.empty() && query_dict_exact(w2, phonetic, translation)) {
            found = true;
        }
    }

    if (!found) return "";

    translation = replace_literal_nl(translation);

    std::string res;
    if (!phonetic.empty()) {
        res += "[" + phonetic + "]\n";
    }
    res += translation;
    res += base_note;
    return res;
}