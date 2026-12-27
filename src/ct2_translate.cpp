#include "ct2_translate.h"
#include <ctranslate2/translator.h>
#include <sentencepiece_processor.h>
#include <memory>
#include <algorithm>
#include <cctype>

static const std::string MODEL_DIR = "./model_ct2";
static const std::string SPM_SRC   = "./model_ct2/source.spm";
static const std::string SPM_TGT   = "./model_ct2/target.spm";

static std::unique_ptr<ctranslate2::Translator> g_translator;
static sentencepiece::SentencePieceProcessor g_sp_src, g_sp_tgt;

bool init_ct2_models() {
    try {
        g_translator = std::make_unique<ctranslate2::Translator>(MODEL_DIR);
        if (!g_sp_src.Load(SPM_SRC).ok()) return false;
        if (!g_sp_tgt.Load(SPM_TGT).ok()) return false;
        return true;
    } catch (...) {
        return false;
    }
}

std::string translate_text(const std::string& text) {
    if (text.empty() || !g_translator) return "";

    std::vector<std::string> src_tokens;
    if (!g_sp_src.Encode(text, &src_tokens).ok()) return "";
    if (src_tokens.empty() || src_tokens.back() != "</s>") {
        src_tokens.push_back("</s>");
    }

    ctranslate2::TranslationOptions opts;
    opts.beam_size = 4;
    opts.max_decoding_length = 256;
    opts.no_repeat_ngram_size = 3;

    auto results = g_translator->translate_batch({src_tokens}, opts);
    if (results.empty() || results[0].hypotheses.empty()) return "";

    std::vector<std::string> clean;
    for (const auto& t : results[0].hypotheses[0]) {
        if (t == "<s>" || t == "</s>" || t == "<pad>") continue;
        clean.push_back(t);
    }

    std::string zh;
    if (!g_sp_tgt.Decode(clean, &zh).ok()) return "";
    return zh;
}

std::vector<std::string> spm_tokenize_words(const std::string& text) {
    std::vector<std::string> raw, out;
    if (!g_sp_src.Encode(text, &raw).ok()) return out;
    for (auto t : raw) {
        // 去掉 ▁ (UTF-8: E2 96 81)
        size_t pos;
        while ((pos = t.find("\xE2\x96\x81")) != std::string::npos)
            t.replace(pos, 3, "");
        if (t.empty() || t == "</s>" || t == "<s>" || t == "<pad>") continue;
        if (t.size() < 2) continue;
        if (!std::all_of(t.begin(), t.end(), [](unsigned char c){ return std::isalpha(c); })) continue;
        std::transform(t.begin(), t.end(), t.begin(), ::tolower);
        out.push_back(t);
    }
    return out;
}