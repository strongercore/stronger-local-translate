#pragma once
#include <string>

// 启动时调用一次，db_path 例如 "./dict.db"
bool init_dict_db(const std::string& db_path);

// 退出时调用
void close_dict_db();

// 查词：返回格式化好的音标+释义+原形提示；找不到返回空串
std::string lookup_dict_word(const std::string& word);