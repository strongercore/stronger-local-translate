#pragma once
#include <string>
#include <vector>

// 启动时调用一次；返回是否成功
bool init_ct2_models();

// 整段英译中
std::string translate_text(const std::string& text);

// 可选：用 source.spm 给右侧单词列表用（模型分词模式）
std::vector<std::string> spm_tokenize_words(const std::string& text);