#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/Fl_Text_Buffer.H>
#include <vector>
#include <string>
#include <set>
#include <regex>
#include <algorithm>
#include <thread>
#include <cstdint>
#include "ct2_translate.h"
#include <iostream>
#include <fstream>
#include <FL/Fl_Hold_Browser.H>
#include <windows.h>
#include <sapi.h>
#include <FL/x.H>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <cctype>
#include "dict_lookup.h"

void speak_text(const std::string& text);
void process_selected_word(const std::string& word);
void tts_thread_func();
std::mutex g_tts_mtx;
std::condition_variable g_tts_cv;
std::wstring g_tts_text;
bool g_tts_has_new = false;
std::atomic<bool> g_tts_stop{false};
std::thread g_tts_thread;
bool g_tts_started = false;

Fl_Hold_Browser *word_browser = nullptr;
std::vector<std::string> current_words;

Fl_Double_Window *win = nullptr;
ISpVoice *g_pVoice = nullptr;

static const int WIN_W = 500;
static const int WIN_H = 320;

static bool is_en_word_char(char c)
{
    unsigned char uc = (unsigned char)c;
    return std::isalpha(uc) || c == '\'' || c == '-';
}

// 从字符串指定位置提取英文单词
static std::string extract_word_at_pos(const std::string &text, int pos)
{
    if (text.empty())
        return "";
    if (pos < 0)
        pos = 0;
    if (pos > (int)text.size())
        pos = (int)text.size();

    int p = pos;
    // 点在单词右边缘时，往左退一格
    if (p > 0 && (p == (int)text.size() || !is_en_word_char(text[p])))
    {
        if (is_en_word_char(text[p - 1]))
            p = p - 1;
    }

    if (p < (int)text.size() && is_en_word_char(text[p]))
    {
        int l = p, r = p;
        while (l > 0 && is_en_word_char(text[l - 1]))
            --l;
        while (r + 1 < (int)text.size() && is_en_word_char(text[r + 1]))
            ++r;
        return text.substr(l, r - l + 1);
    }

    if (p > 0 && is_en_word_char(text[p - 1]))
    {
        int l = p - 1, r = p - 1;
        while (l > 0 && is_en_word_char(text[l - 1]))
            --l;
        while (r + 1 < (int)text.size() && is_en_word_char(text[r + 1]))
            ++r;
        return text.substr(l, r - l + 1);
    }
    return "";
}

class LocalTextEditor : public Fl_Text_Editor
{
public:
    bool sync_word_on_cursor = false;
    using Fl_Text_Editor::Fl_Text_Editor;

    int handle(int event) override
    {
        // 滚轮：只滚当前悬停控件
        if (event == FL_MOUSEWHEEL)
        {
            if (!Fl::event_inside(this))
                return 0;

            int dy = Fl::event_dy();
            if (dy != 0)
            {
                int line_step = 3;
                int lines = (dy > 0 ? line_step : -line_step);
                int top_line = scroll_row();
                int new_top = top_line + lines;
                if (new_top < 1)
                    new_top = 1;
                scroll(new_top, scroll_col());
                return 1;
            }
        }

        int ret = Fl_Text_Editor::handle(event);

        // 鼠标松开/键盘抬起后再同步，此时光标和选区已更新
        if (sync_word_on_cursor && (event == FL_RELEASE || event == FL_KEYUP))
        {
            if (event == FL_RELEASE && !Fl::event_inside(this))
                return ret;
            sync_word_to_browser();
        }
        return ret;
    }
    void sync_word_to_browser()
    {
        if (!buffer() || !word_browser)
            return;
        const char *raw = buffer()->text();
        if (!raw)
            return;
        std::string full(raw);
        if (full.empty())
            return;

        std::string word = extract_word_at_pos(full, insert_position());
        if (word.empty())
            return;

        std::string lw = word;
        std::transform(lw.begin(), lw.end(), lw.begin(),
                       [](unsigned char c)
                       { return (char)std::tolower(c); });

        int found = -1;
        for (size_t i = 0; i < current_words.size(); ++i)
        {
            if (current_words[i] == lw)
            {
                found = (int)i;
                break;
            }
        }

        if (found < 0)
        {
            size_t pos = lw.find_first_of("'-");
            if (pos != std::string::npos)
            {
                std::string part = lw.substr(0, pos);
                if (part.size() >= 2)
                {
                    for (size_t i = 0; i < current_words.size(); ++i)
                    {
                        if (current_words[i] == part)
                        {
                            found = (int)i;
                            break;
                        }
                    }
                }
            }
        }

        if (found >= 0)
        {
            int line = found + 1;
            bool changed = (word_browser->value() != line);
            word_browser->value(line);
            word_browser->display(line);
            word_browser->redraw();
            if (changed)
            {
                process_selected_word(current_words[found]);
            }
        }
    }
};

class LocalWordBrowser : public Fl_Hold_Browser
{
public:
    using Fl_Hold_Browser::Fl_Hold_Browser;
    int handle(int event) override
    {
        if (event == FL_MOUSEWHEEL && !Fl::event_inside(this))
            return 0;
        return Fl_Hold_Browser::handle(event);
    }
};

// 左侧
Fl_Box *lab_en = nullptr;
LocalTextEditor *input_editor = nullptr;
Fl_Text_Buffer *input_buf = nullptr;

Fl_Button *btn_translate = nullptr;
Fl_Button *btn_clipboard = nullptr;
Fl_Button *btn_clear = nullptr;
Fl_Button *btn_speak = nullptr;
Fl_Button *btn_tokenize = nullptr;

Fl_Box *lab_zh = nullptr;
Fl_Text_Editor *output_editor = nullptr;
Fl_Text_Buffer *output_buf = nullptr;

// 右侧

Fl_Box *lab_dict = nullptr;
Fl_Text_Editor *dict_editor = nullptr;
Fl_Text_Buffer *dict_buf = nullptr;

Fl_Box *lab_model = nullptr;
Fl_Text_Editor *model_editor = nullptr;
Fl_Text_Buffer *model_buf = nullptr;
void awake_update_text(void *data);

// 分词模式：false=模型分词，true=正则
bool use_regex_tokenizer = false;

// ---------- 后台线程安全更新 UI ----------
void set_buf_text(Fl_Text_Buffer *buf, const std::string &text)
{
    Fl::awake(awake_update_text, (void *)new std::pair<Fl_Text_Buffer *, std::string>(buf, text));
}

void set_buttons_enabled(bool en)
{
    Fl::awake((void *)(intptr_t)(en ? 1 : 0));
}

std::string look_up_word(const std::string &word)
{
    // 暂时走模型翻译（词典还没接）
    return translate_text(word);
}

std::string get_clipboard_utf8()
{
    std::string result;
    if (!OpenClipboard(nullptr))
        return result;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h)
    {
        wchar_t *wptr = (wchar_t *)GlobalLock(h);
        if (wptr)
        {
            int len = WideCharToMultiByte(CP_UTF8, 0, wptr, -1, nullptr, 0, nullptr, nullptr);
            if (len > 0)
            {
                result.resize(len);
                WideCharToMultiByte(CP_UTF8, 0, wptr, -1, &result[0], len, nullptr, nullptr);
                if (!result.empty() && result.back() == '\0')
                    result.pop_back();
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return result;
}

void speak_text(const std::string &text)
{
    if (text.empty())
        return;

    int wlen = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring wtext(wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wtext[0], wlen);
    if (!wtext.empty() && wtext.back() == L'\0')
        wtext.pop_back();

    if (!g_tts_started)
    {
        g_tts_started = true;
        g_tts_stop = false;
        g_tts_thread = std::thread(tts_thread_func);
    }

    {
        std::lock_guard<std::mutex> lk(g_tts_mtx);
        g_tts_text = wtext;
        g_tts_has_new = true;
    }
    g_tts_cv.notify_one();
}

void process_selected_word(const std::string &word)
{
    if (word.empty())
        return;

    speak_text(word);

    std::thread([word]()
    {
        std::string dict_res = lookup_dict_word(word);
        if (dict_res.empty()) dict_res = "词典未收录";
        set_buf_text(dict_buf, dict_res);

        std::string model_res = translate_text(word);
        set_buf_text(model_buf, model_res);
    }).detach();
}

void tts_thread_func()
{
    CoInitialize(nullptr);

    while (true)
    {
        std::wstring text;
        bool has_new = false;
        {
            std::unique_lock<std::mutex> lk(g_tts_mtx);
            g_tts_cv.wait(lk, []
                          { return g_tts_stop.load() || g_tts_has_new; });

            if (g_tts_stop.load())
                break;

            text = g_tts_text;
            g_tts_has_new = false;
            has_new = true;
        }

        if (!g_pVoice)
        {
            CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL,
                             IID_ISpVoice, (void **)&g_pVoice);
            if (g_pVoice)
                g_pVoice->SetRate(-1);
        }

        if (g_pVoice && has_new && !text.empty())
        {
            // 先清掉正在播放/排队的
            g_pVoice->Speak(NULL, SPF_PURGEBEFORESPEAK, NULL);
            // 异步开始读，立刻返回
            g_pVoice->Speak(text.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK, NULL);
        }

        // 在播的时候，轮询等待：要么播完，要么有新任务，要么停止
        while (g_pVoice)
        {
            if (g_tts_stop.load())
                break;

            bool new_task = false;
            {
                std::lock_guard<std::mutex> lk(g_tts_mtx);
                new_task = g_tts_has_new;
            }
            if (new_task)
                break; // 跳回外层，马上打断读新词

            SPVOICESTATUS status;
            g_pVoice->GetStatus(&status, NULL);
            if (status.dwRunningState == SPRS_DONE)
                break;

            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    if (g_pVoice)
    {
        g_pVoice->Speak(NULL, SPF_PURGEBEFORESPEAK, NULL);
        g_pVoice->Release();
        g_pVoice = nullptr;
    }
    CoUninitialize();
}
// ---------- 布局 ----------
void layout_ui()
{
    if (!win)
        return;
    int W = win->w();
    int H = win->h();
    int pad = 1;
    int label_w = 14;

    int right_w = 140;
    int right_x = W - right_w - pad;

    int left_x = 0;
    int content_x = left_x + label_w;
    int content_w = right_x - content_x;

    int top_y = 0;
    int btn_h = 26;
    int gap = 1;

    int usable_h = H - 2 * pad - btn_h - 2 * gap;
    int half_h = usable_h / 2;
    int input_h = half_h;
    int output_h = usable_h - half_h;

    lab_en->resize(left_x, top_y, label_w, 20);
    lab_en->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    input_editor->resize(content_x, top_y, content_w, input_h);

    int by = top_y + input_h + gap;
    int bw = content_w / 5;
    btn_translate->resize(content_x + bw * 0, by, bw, btn_h);
    btn_clipboard->resize(content_x + bw * 1, by, bw, btn_h);
    btn_clear->resize(content_x + bw * 2, by, bw, btn_h);
    btn_speak->resize(content_x + bw * 3, by, bw, btn_h);
    btn_tokenize->resize(content_x + bw * 4, by, content_w - bw * 4, btn_h);

    int out_y = by + btn_h + gap;
    lab_zh->resize(left_x, out_y, label_w, 20);
    lab_zh->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    output_editor->resize(content_x, out_y, content_w, output_h);

    int rx = right_x;
    int rw = right_w - 1;
    int bottom_y = out_y + output_h;

    int title_h = 13;
    int res_h = 45;
    int res_gap = -2;

    int model_box_y = bottom_y - res_h;
    int model_title_y = model_box_y - title_h;
    int dict_box_y = model_title_y - res_gap - res_h;
    int dict_title_y = dict_box_y - title_h;

    int scroll_h = dict_title_y;
    if (scroll_h < 40)
        scroll_h = 40;

    lab_dict->resize(rx, dict_title_y, rw, title_h);
    lab_dict->box(FL_NO_BOX);
    lab_dict->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    dict_editor->resize(rx, dict_box_y, rw, res_h);
    dict_editor->box(FL_DOWN_BOX);

    lab_model->resize(rx, model_title_y, rw, title_h);
    lab_model->box(FL_NO_BOX);
    lab_model->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    model_editor->resize(rx, model_box_y, rw, res_h);
    model_editor->box(FL_DOWN_BOX);

    word_browser->resize(rx, 0, rw, scroll_h);
    Fl::redraw();
}

void cb_word_browser(Fl_Widget *, void *)
{
    int sel_line = word_browser->value();
    if (sel_line < 1)
        return;
    int idx = sel_line - 1;
    if (idx < 0 || idx >= (int)current_words.size())
        return;
    process_selected_word(current_words[idx]);
}

void clear_word_buttons()
{
    word_browser->clear();
    current_words.clear();
    word_browser->redraw();
}

void rebuild_word_buttons(const std::string &raw_text)
{
    word_browser->clear();
    current_words.clear();

    std::set<std::string> valid_words;

    if (use_regex_tokenizer)
    {
        std::regex re(R"([A-Za-z]+(?:['-][A-Za-z]+)*)");
        auto begin = std::sregex_iterator(raw_text.begin(), raw_text.end(), re);
        auto end = std::sregex_iterator();
        for (auto it = begin; it != end; ++it)
        {
            std::string w = it->str();
            std::transform(w.begin(), w.end(), w.begin(), ::tolower);
            if (w.size() >= 2)
                valid_words.insert(w);
        }
    }
    else
    {
        std::vector<std::string> spm_words = spm_tokenize_words(raw_text);
        for (auto &w : spm_words)
        {
            if (w.size() >= 2)
                valid_words.insert(w);
        }
    }

    current_words.assign(valid_words.begin(), valid_words.end());
    for (auto &w : current_words)
    {
        word_browser->add(w.c_str());
    }
    word_browser->redraw();
}
// ---------- 主功能回调 ----------
void on_translate_cb(Fl_Widget *, void *)
{
    std::string text = input_buf->text();
    // 去首尾空白
    size_t a = text.find_first_not_of(" \t\r\n");
    size_t b = text.find_last_not_of(" \t\r\n");
    if (a == std::string::npos)
        return;
    text = text.substr(a, b - a + 1);

    rebuild_word_buttons(text); // 先切词生成按钮

    std::thread([text]()
                {
        std::string res = translate_text(text);
        set_buf_text(output_buf, res); })
        .detach();
}

void awake_update_text(void *data)
{
    auto *p = (std::pair<Fl_Text_Buffer *, std::string> *)data;
    if (p)
    {
        p->first->text(p->second.c_str());
        delete p;
    }
}

void on_clipboard_cb(Fl_Widget *, void *)
{
    std::string text = get_clipboard_utf8();
    if (text.empty())
        return;

    input_buf->text(text.c_str());
    rebuild_word_buttons(text);

    std::thread([text]()
                {
        std::string res = translate_text(text);
        set_buf_text(output_buf, res); })
        .detach();
}

void on_clear_cb(Fl_Widget *, void *)
{
    input_buf->text("");
    output_buf->text("");
    dict_buf->text("");
    model_buf->text("");
    clear_word_buttons();
}

void on_speak_cb(Fl_Widget *, void *)
{
    std::string text = input_buf->text();
    if (text.empty())
        return;
    speak_text(text);
}

void on_tokenize_cb(Fl_Widget *, void *)
{
    use_regex_tokenizer = !use_regex_tokenizer;
    btn_tokenize->label(use_regex_tokenizer ? "分词:正则" : "分词:模型");
    std::string text = input_buf->text();
    if (!text.empty())
    {
        rebuild_word_buttons(text);
    }
    btn_tokenize->redraw();
}

// 窗口关闭 + resize
void on_win_event(Fl_Widget *w, void *)
{
    if (Fl::event() == FL_CLOSE)
    {
        g_tts_stop = true;
        g_tts_cv.notify_all();
        if (g_tts_thread.joinable())
        {
            g_tts_thread.join();
        }
        close_dict_db();
        win->hide();
        return;
    }
    layout_ui();
}

int main(int argc, char **argv)
{
    // 强者系列｜暖米纸质护眼，和记事簿统一风格
    Fl_Color COL_WIN_BG = fl_rgb_color(240, 239, 226);      // 窗口底色（和你原来 0xF0,0xEF,0xE2 接近，微调对齐）
    Fl_Color COL_PANEL = fl_rgb_color(253, 251, 244);       // 文本框底色
    Fl_Color COL_BTN_NORM = fl_rgb_color(224, 221, 213);    // 按钮常态
    Fl_Color COL_ACCENT = fl_rgb_color(142, 70, 50);        // 选中高亮（棕红强者色）
    Fl_Color COL_ACCENT_TEXT = fl_rgb_color(240, 234, 220); // 文字选中背景
    Fl_Color COL_TEXT_MAIN = fl_rgb_color(32, 32, 32);      // 主要文字，深炭灰，不刺眼
    Fl_Color COL_TEXT_SUB = fl_rgb_color(95, 100, 104);     // 小字标签、次要文字

    if (!init_ct2_models())
    {
        std::cerr << "init_ct2_models failed\n";
    }
    if (!init_dict_db("./dict.db")) {
        std::cerr << "init_dict_db failed\n";
    }
    Fl::lock();
    win = new Fl_Double_Window(WIN_W, WIN_H, "本地离线翻译｜CPU版");
    win->color(COL_WIN_BG);

    lab_en = new Fl_Box(0, 0, 1, 1, "英");
    lab_en->labelsize(11);
    lab_en->align(FL_ALIGN_LEFT | FL_ALIGN_TOP);
    lab_en->labelcolor(COL_TEXT_SUB);

    input_buf = new Fl_Text_Buffer();
    input_editor = new LocalTextEditor(0, 0, 1, 1);
    input_editor->sync_word_on_cursor = true;
    input_editor->scrollbar_width(0);
    input_editor->buffer(input_buf);
    input_editor->textsize(17);
    input_editor->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    input_editor->color(COL_PANEL);
    input_editor->textcolor(COL_TEXT_MAIN);
    input_editor->selection_color(COL_ACCENT_TEXT);

    btn_translate = new Fl_Button(0, 0, 1, 1, "翻译文章");
    btn_clipboard = new Fl_Button(0, 0, 1, 1, "读剪贴板");
    btn_clear = new Fl_Button(0, 0, 1, 1, "清空输入");
    btn_speak = new Fl_Button(0, 0, 1, 1, "朗读英文");
    btn_tokenize = new Fl_Button(0, 0, 1, 1, use_regex_tokenizer ? "分词:正则" : "分词:模型");

    btn_translate->color(COL_BTN_NORM);
    btn_clipboard->color(COL_BTN_NORM);
    btn_clear->color(COL_BTN_NORM);
    btn_speak->color(COL_BTN_NORM);
    btn_tokenize->color(COL_BTN_NORM);

    btn_translate->labelcolor(COL_TEXT_MAIN);
    btn_clipboard->labelcolor(COL_TEXT_MAIN);
    btn_clear->labelcolor(COL_TEXT_MAIN);
    btn_speak->labelcolor(COL_TEXT_MAIN);
    btn_tokenize->labelcolor(COL_TEXT_MAIN);

    btn_translate->callback(on_translate_cb);
    btn_clipboard->callback(on_clipboard_cb);
    btn_clear->callback(on_clear_cb);
    btn_speak->callback(on_speak_cb);
    btn_tokenize->callback(on_tokenize_cb);

    lab_zh = new Fl_Box(0, 0, 1, 1, "中");
    lab_zh->labelsize(11);
    lab_zh->align(FL_ALIGN_LEFT | FL_ALIGN_TOP);
    lab_zh->labelcolor(COL_TEXT_SUB);

    output_buf = new Fl_Text_Buffer();
    output_editor = new LocalTextEditor(0, 0, 1, 1);
    output_editor->buffer(output_buf);
    output_editor->textsize(17);
    output_editor->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    output_editor->scrollbar_width(0);
    output_editor->color(COL_PANEL);
    output_editor->textcolor(COL_TEXT_MAIN);
    output_editor->selection_color(COL_ACCENT_TEXT);

    word_browser = new LocalWordBrowser(0, 0, 1, 1);
    word_browser->callback(cb_word_browser);
    word_browser->textsize(16);
    word_browser->color(COL_PANEL);
    word_browser->textcolor(COL_TEXT_MAIN);
    word_browser->selection_color(COL_ACCENT);

    lab_dict = new Fl_Box(0, 0, 1, 1, "词典释义");
    lab_dict->labelsize(10);
    lab_dict->align(FL_ALIGN_LEFT);
    lab_dict->labelcolor(COL_TEXT_SUB);

    dict_buf = new Fl_Text_Buffer();
    dict_editor = new LocalTextEditor(0, 0, 1, 1);
    dict_editor->buffer(dict_buf);
    dict_editor->textsize(14);
    dict_editor->scrollbar_width(0);
    dict_editor->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    dict_editor->color(COL_PANEL);
    dict_editor->textcolor(COL_TEXT_MAIN);
    dict_editor->selection_color(COL_ACCENT_TEXT);

    lab_model = new Fl_Box(0, 0, 1, 1, "模型翻译");
    lab_model->labelsize(10);
    lab_model->align(FL_ALIGN_LEFT);
    lab_model->labelcolor(COL_TEXT_SUB);

    model_buf = new Fl_Text_Buffer();
    model_editor = new LocalTextEditor(0, 0, 1, 1);
    model_editor->buffer(model_buf);
    model_editor->textsize(14);
    model_editor->scrollbar_width(0);
    model_editor->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    model_editor->color(COL_PANEL);
    model_editor->textcolor(COL_TEXT_MAIN);
    model_editor->selection_color(COL_ACCENT_TEXT);

    win->resizable(win);
    win->callback(on_win_event);
    win->size_range(500, 320);
    win->end();
    win->show();
    SetWindowPos(fl_xid(win), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    layout_ui();
    return Fl::run();
}