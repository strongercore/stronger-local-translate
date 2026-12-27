import csv, os, sqlite3

CSV_PATH = "stardict.csv"
DB_PATH = "dict.db"

def clean_word(w):
    return w.lstrip("'").strip()

def main():
    if not os.path.exists(CSV_PATH):
        print("找不到", CSV_PATH)
        return

    conn = sqlite3.connect(DB_PATH)
    cur = conn.cursor()

    # 仅导入阶段提速，成品程序查询不要这两句
    cur.execute("PRAGMA synchronous=OFF;")
    cur.execute("PRAGMA journal_mode=MEMORY;")

    cur.execute("DROP TABLE IF EXISTS dict;")
    cur.execute("DROP TABLE IF EXISTS lemma;")

    cur.execute("""
        CREATE TABLE dict (
            word TEXT PRIMARY KEY,
            word_lower TEXT,
            word_clean TEXT,
            phonetic TEXT,
            translation TEXT,
            definition TEXT,
            exchange TEXT
        );
    """)

    cur.execute("""
        CREATE TABLE lemma (
            inflected TEXT,
            base_word TEXT,
            type TEXT,
            UNIQUE(inflected, base_word, type)
        );
    """)

    dict_rows, lemma_rows = [], []
    count = 0
    header_skipped = False

    with open(CSV_PATH, "r", encoding="utf-8", errors="replace", newline="") as f:
        reader = csv.reader(f)
        for row in reader:
            if not row:
                continue

            if not header_skipped:
                if row[0].strip().lower() == "word":
                    header_skipped = True
                    continue
                else:
                    header_skipped = True

            # 补齐字段，防止下标越界
            while len(row) < 13:
                row.append("")

            word = row[0].strip()
            if not word:
                continue

            phonetic = row[1].strip()
            definition = row[2].strip()
            translation = row[3].strip()
            exchange = row[10].strip()

            wl = word.lower()
            wc = clean_word(word).lower()

            dict_rows.append((word, wl, wc, phonetic, translation, definition, exchange))

            if exchange:
                for p in exchange.split("/"):
                    if ":" not in p:
                        continue
                    k, v = p.split(":", 1)
                    k = k.strip()
                    v = v.strip().lower()
                    if not v:
                        continue
                    if k in ("p","d","i","3","s","r","t"):
                        lemma_rows.append((v, wl, k))
                    elif k == "0":
                        lemma_rows.append((wl, v, "base"))
                    elif k == "1":
                        pass

            count += 1
            if len(dict_rows) >= 10000:
                cur.executemany("INSERT OR IGNORE INTO dict VALUES (?,?,?,?,?,?,?)", dict_rows)
                cur.executemany("INSERT OR IGNORE INTO lemma VALUES (?,?,?)", lemma_rows)
                dict_rows.clear()
                lemma_rows.clear()
                print("已处理", count)

    # 刷剩下的
    if dict_rows:
        cur.executemany("INSERT OR IGNORE INTO dict VALUES (?,?,?,?,?,?,?)", dict_rows)
        cur.executemany("INSERT OR IGNORE INTO lemma VALUES (?,?,?)", lemma_rows)

    # 索引
    cur.execute("CREATE INDEX idx_dict_lower ON dict(word_lower);")
    cur.execute("CREATE INDEX idx_dict_clean ON dict(word_clean);")
    cur.execute("CREATE INDEX idx_lemma_inflected ON lemma(inflected);")
    cur.execute("CREATE INDEX idx_lemma_base ON lemma(base_word);")

    conn.commit()
    conn.close()
    print("完成：", count, "行，输出 ->", DB_PATH)

if __name__ == "__main__":
    main()
