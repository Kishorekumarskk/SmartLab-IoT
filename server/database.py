"""
database.py - SQLite storage for the lab server (file: lab_inventory.db).

Tables
  members       one row per student ID card
  items         one row per NFC tag = one physical item (Arduino Uno #2, ...)
  transactions  one row per visit (borrow or return), from the ESP32 node
  txn_items     which tags were scanned in that visit
  events        unknown cards/tags, partial scans, cancels
  nodes         when the ESP32 was last seen
"""
import datetime
import sqlite3
import zlib

SCHEMA = """
CREATE TABLE IF NOT EXISTS members (
    card_uid     TEXT PRIMARY KEY,
    student_name TEXT NOT NULL,
    register_num TEXT,
    quota_limit  INTEGER DEFAULT 5
);
CREATE TABLE IF NOT EXISTS items (
    tag_uid    TEXT PRIMARY KEY,         -- NFC sticker UID
    item_name  TEXT NOT NULL,            -- "Arduino Uno #2" (shown on the OLED)
    item_type  TEXT NOT NULL,            -- "Arduino Uno"   (used for stock counts)
    status     TEXT DEFAULT 'IN',        -- IN = in the lab box, OUT = borrowed
    holder_uid TEXT,                     -- card UID of the student who has it
    since      TEXT                      -- when it was borrowed
);
CREATE TABLE IF NOT EXISTS transactions (
    trans_id     INTEGER PRIMARY KEY AUTOINCREMENT,
    node_id      TEXT,
    local_id     TEXT,                   -- id made by the ESP32 (stops double-saving)
    card_uid     TEXT,
    txn_type     TEXT,                   -- BORROW / RETURN
    wanted_qty   INTEGER,                -- number typed on the keypad
    scanned_qty  INTEGER,                -- number of tags actually scanned
    status       TEXT,                   -- OK / PARTIAL / REVIEWED
    review_note  TEXT,
    time_approx  INTEGER DEFAULT 0,      -- 1 = sent after a node restart, time is approximate
    timestamp    TEXT,
    UNIQUE(node_id, local_id)
);
CREATE TABLE IF NOT EXISTS txn_items (
    trans_id  INTEGER,
    tag_uid   TEXT,
    item_name TEXT                       -- name at the time of the visit (history keeps it even if deleted)
);
CREATE TABLE IF NOT EXISTS events (
    event_id   INTEGER PRIMARY KEY AUTOINCREMENT,
    node_id    TEXT,
    event_type TEXT,                     -- UNKNOWN_CARD / UNKNOWN_TAG / PARTIAL_SCAN / ...
    detail     TEXT,
    card_uid   TEXT,
    timestamp  TEXT
);
CREATE TABLE IF NOT EXISTS write_jobs (     -- "write this text into a card" requests from the dashboard
    job_id    INTEGER PRIMARY KEY AUTOINCREMENT,
    uid       TEXT,                      -- card that must be tapped ("" = any card)
    text      TEXT,
    label     TEXT,                      -- what the card is, shown on the OLED ("ESP-32 Board #2")
    status    TEXT,                      -- pending / active (reader waiting for the tap) / done / failed / cancelled
    error     TEXT,
    card_uid  TEXT,                      -- card that was actually written
    created   TEXT,
    picked_at TEXT,
    done_at   TEXT
);
CREATE TABLE IF NOT EXISTS settings (        -- dashboard settings shared by every browser (loan limit, ...)
    key   TEXT PRIMARY KEY,
    value TEXT
);
CREATE TABLE IF NOT EXISTS nodes (
    node_id   TEXT PRIMARY KEY,
    last_seen TEXT,
    ip        TEXT
);
"""

# How many items a student holds = items with status OUT and their card as holder
HOLDING = "(SELECT COUNT(*) FROM items i WHERE i.status='OUT' AND i.holder_uid=m.card_uid)"


def now(offset_s=0):
    t = datetime.datetime.now() - datetime.timedelta(seconds=max(0, offset_s))
    return t.isoformat(sep=" ", timespec="seconds")


def connect(path):
    conn = sqlite3.connect(path, timeout=10, check_same_thread=False)
    conn.row_factory = sqlite3.Row
    conn.execute("PRAGMA journal_mode=WAL")
    return conn


def init_db(conn):
    conn.executescript(SCHEMA)
    for sql in ("ALTER TABLE txn_items ADD COLUMN item_name TEXT",   # older databases get the new columns
                "ALTER TABLE items ADD COLUMN tag_text TEXT",       # what the reader last found INSIDE the tag
                "ALTER TABLE items ADD COLUMN tag_status TEXT",     # text found / empty / locked / ...
                "ALTER TABLE items ADD COLUMN write_text TEXT",     # text the dashboard wants written into the tag
                "ALTER TABLE items ADD COLUMN write_status TEXT",   # pending / done / failed: <why>
                "ALTER TABLE items ADD COLUMN write_at TEXT"):
        try:
            conn.execute(sql)
        except sqlite3.OperationalError:
            pass   # column already there
    conn.commit()


SETTING_DEFAULTS = {"loan_hours": "24"}


def get_settings(conn):
    out = dict(SETTING_DEFAULTS)
    for r in conn.execute("SELECT key, value FROM settings"):
        out[r["key"]] = r["value"]
    return out


def set_setting(conn, key, value):
    if key not in SETTING_DEFAULTS:
        raise ValueError("Unknown setting: " + key)
    conn.execute("INSERT INTO settings(key, value) VALUES (?, ?) "
                 "ON CONFLICT(key) DO UPDATE SET value=excluded.value", (key, str(value)))
    conn.commit()


def rows(cur):
    return [dict(r) for r in cur.fetchall()]


def clean_uid(uid):
    return "".join(ch for ch in str(uid).upper() if ch in "0123456789ABCDEF")


# ---------------- members ----------------
def add_member(conn, uid, name, reg, quota=5):
    uid = clean_uid(uid)
    # The node only sends a student when the card holds a register number, so a card that was
    # wrongly saved as an item before is moved over to the students list.
    if conn.execute("SELECT 1 FROM items WHERE tag_uid=? AND status='OUT'", (uid,)).fetchone():
        raise ValueError("This UID is an item that is borrowed right now - return or delete it first")
    conn.execute("DELETE FROM items WHERE tag_uid=?", (uid,))
    conn.execute(
        "INSERT INTO members(card_uid, student_name, register_num, quota_limit) VALUES (?,?,?,?) "
        "ON CONFLICT(card_uid) DO UPDATE SET student_name=excluded.student_name, "
        "register_num=excluded.register_num, quota_limit=excluded.quota_limit",
        (uid, name, reg, quota))
    conn.commit()


# ---------------- items (tags) ----------------
def add_item(conn, uid, item_type, item_name=""):
    """Register one tag. If no name is given, it becomes '<type> #<next number>'."""
    uid = clean_uid(uid)
    if conn.execute("SELECT 1 FROM members WHERE card_uid=?", (uid,)).fetchone():
        raise ValueError("This UID is already registered as a student ID card")
    item_type = item_type.strip()
    if not item_name:
        old = conn.execute("SELECT item_name FROM items WHERE tag_uid=?", (uid,)).fetchone()
        if old and old["item_name"].startswith(item_type + " #"):
            item_name = old["item_name"]
        else:
            n = conn.execute("SELECT COUNT(*) FROM items WHERE item_type=?", (item_type,)).fetchone()[0]
            item_name = "%s #%d" % (item_type, n + 1)
    conn.execute(
        "INSERT INTO items(tag_uid, item_name, item_type) VALUES (?,?,?) "
        "ON CONFLICT(tag_uid) DO UPDATE SET item_name=excluded.item_name, item_type=excluded.item_type",
        (uid, item_name[:21], item_type[:21]))
    conn.commit()
    return item_name[:21]


# ---------------- node data ----------------
def node_sync(conn):
    """Everything the ESP32 needs to work offline."""
    members = [{"uid": r["card_uid"], "name": r["student_name"], "quota": r["quota_limit"],
                "out": r["holding"]}
               for r in conn.execute("SELECT m.*, %s AS holding FROM members m" % HOLDING)]
    tags = [{"uid": r["tag_uid"], "name": r["item_name"], "type": r["item_type"],
             "in": r["status"] == "IN", "holder": r["holder_uid"] or ""}
            for r in conn.execute("SELECT * FROM items ORDER BY item_type, item_name")]
    return {"members": members, "tags": tags}


def touch_node(conn, node_id, ip):
    conn.execute("INSERT INTO nodes VALUES (?,?,?) ON CONFLICT(node_id) DO UPDATE SET "
                 "last_seen=excluded.last_seen, ip=excluded.ip", (node_id, now(), ip))
    conn.commit()


def ensure_known(conn, d):
    """The node sends names with every visit. Anything the laptop doesn't know yet (added on the
    node while offline, or lost in a reset) is saved now, so the dashboard shows names, not codes."""
    uid = clean_uid(d.get("uid", ""))
    if d.get("name") and not conn.execute("SELECT 1 FROM members WHERE card_uid=?", (uid,)).fetchone() \
            and not conn.execute("SELECT 1 FROM items WHERE tag_uid=?", (uid,)).fetchone():
        conn.execute("INSERT INTO members(card_uid, student_name, register_num, quota_limit) VALUES (?,?,?,5)",
                     (uid, str(d["name"])[:40], str(d.get("reg", ""))[:24]))
        print("[AUTO-ADD] student", d["name"], uid)
    names = {}
    for it in d.get("items", []):
        t = clean_uid(it.get("uid", ""))
        if not t or not it.get("name"):
            continue
        names[t] = str(it["name"])[:21]
        if not conn.execute("SELECT 1 FROM items WHERE tag_uid=?", (t,)).fetchone() \
                and not conn.execute("SELECT 1 FROM members WHERE card_uid=?", (t,)).fetchone():
            conn.execute("INSERT INTO items(tag_uid, item_name, item_type) VALUES (?,?,?)",
                         (t, names[t], str(it.get("type") or names[t].split(" #")[0])[:21]))
            print("[AUTO-ADD] instrument", names[t], t)
    return names


def record_transaction(conn, d):
    """Save one visit from the node. Returns (is_new, member_dict, [tag states])."""
    age = int(d.get("age_s", -1))
    tags = [clean_uid(t) for t in d.get("tags", [])]
    names = ensure_known(conn, d)
    when = now(age if age >= 0 else 0)
    cur = conn.execute(
        "INSERT OR IGNORE INTO transactions(node_id, local_id, card_uid, txn_type, wanted_qty,"
        " scanned_qty, status, time_approx, timestamp) VALUES (?,?,?,?,?,?,?,?,?)",
        (d["node"], d["local_id"], clean_uid(d["uid"]), d["type"], int(d["wanted"]), len(tags),
         d.get("status", "OK"), 1 if age < 0 else 0, when))
    is_new = cur.rowcount == 1
    if is_new:   # only apply it once, even if the node sends it twice
        tid = cur.lastrowid
        for t in tags:
            row = conn.execute("SELECT item_name FROM items WHERE tag_uid=?", (t,)).fetchone()
            conn.execute("INSERT INTO txn_items(trans_id, tag_uid, item_name) VALUES (?,?,?)",
                         (tid, t, names.get(t) or (row["item_name"] if row else None)))
            if d["type"] == "BORROW":
                conn.execute("UPDATE items SET status='OUT', holder_uid=?, since=? WHERE tag_uid=?",
                             (clean_uid(d["uid"]), when, t))
            else:
                conn.execute("UPDATE items SET status='IN', holder_uid=NULL, since=NULL "
                             "WHERE tag_uid=?", (t,))
    conn.commit()
    m = conn.execute("SELECT m.card_uid, %s AS holding FROM members m WHERE m.card_uid=?" % HOLDING,
                     (clean_uid(d["uid"]),)).fetchone()
    member = {"uid": m["card_uid"], "out": m["holding"]} if m else None
    states = [{"uid": r["tag_uid"], "in": r["status"] == "IN", "holder": r["holder_uid"] or ""}
              for r in conn.execute("SELECT * FROM items WHERE tag_uid IN (%s)" %
                                    ",".join("?" * len(tags)), tags)] if tags else []
    return is_new, member, states


def log_event(conn, node, event_type, detail, uid, age_s=-1):
    conn.execute("INSERT INTO events(node_id, event_type, detail, card_uid, timestamp) "
                 "VALUES (?,?,?,?,?)", (node, event_type, detail, clean_uid(uid or ""),
                                         now(max(age_s, 0))))
    conn.commit()


# ---------------- reading / writing what is INSIDE a tag ----------------
def next_name(conn, item_type, uid):
    n = 0
    for r in conn.execute("SELECT item_name FROM items WHERE item_type=? AND tag_uid<>?", (item_type, uid)):
        try:
            n = max(n, int(r["item_name"].rsplit("#", 1)[1]))
        except (IndexError, ValueError):
            pass
    return "%s #%d" % (item_type[:17], n + 1)


def update_item(conn, uid, item_type, item_name="", write=True, write_text=""):
    """Rename an instrument from the dashboard; optionally WRITE text into the tag (default: its kind).
    The reader picks the job up within seconds and asks for the tag to be tapped."""
    uid, item_type = clean_uid(uid), item_type.strip()[:17]
    row = conn.execute("SELECT * FROM items WHERE tag_uid=?", (uid,)).fetchone()
    if not row:
        raise ValueError("No instrument with this tag UID")
    if not item_type:
        raise ValueError("Kind of instrument is required")
    if not item_name:
        item_name = row["item_name"] if row["item_type"] == item_type else next_name(conn, item_type, uid)
    conn.execute("UPDATE items SET item_type=?, item_name=? WHERE tag_uid=?", (item_type, item_name[:21], uid))
    conn.commit()
    if write:
        add_write_job(conn, uid, (write_text or item_type).strip(), item_name[:21])
    return item_name[:21]


# ---------------- direct writes ("write this text into that card") ----------------
MAX_TEXT = 36   # what fits on every supported card (MIFARE 1K sector 1, NTAG, Ultralight)


def add_write_job(conn, uid, text, label=""):
    uid, text = clean_uid(uid or ""), (text or "").strip()
    if not text:
        raise ValueError("Type the text to write")
    if len(text) > MAX_TEXT:
        raise ValueError("Too long: %d letters, max %d" % (len(text), MAX_TEXT))
    if not label and uid:
        r = conn.execute("SELECT item_name AS n FROM items WHERE tag_uid=? UNION "
                         "SELECT student_name FROM members WHERE card_uid=?", (uid, uid)).fetchone()
        label = r["n"] if r else uid
    conn.execute("UPDATE write_jobs SET status='cancelled' WHERE status IN ('pending','active') AND uid=?", (uid,))
    cur = conn.execute("INSERT INTO write_jobs(uid, text, label, status, created) VALUES (?,?,?,'pending',?)",
                       (uid, text, label[:21], now()))
    if uid:
        conn.execute("UPDATE items SET write_text=?, write_status='pending', write_at=? WHERE tag_uid=?", (text, now(), uid))
    conn.commit()
    return cur.lastrowid


def data_version(conn):
    """A number that changes whenever a student or instrument is added, renamed, borrowed or returned.
    The reader checks it every 2 s and downloads fresh lists only when it changed."""
    items = [tuple(r) for r in conn.execute(
        "SELECT tag_uid, item_name, item_type, status, holder_uid FROM items ORDER BY tag_uid")]
    members = [tuple(r) for r in conn.execute(
        "SELECT card_uid, student_name, quota_limit FROM members ORDER BY card_uid")]
    return zlib.crc32(repr((items, members)).encode()) or 1


def next_write_job(conn):
    """For the reader: the oldest job not finished. A job the reader took but never answered (e.g. it
    restarted) is offered again after 60 s."""
    stale = now(60)
    r = conn.execute("""SELECT * FROM write_jobs WHERE status='pending' OR (status='active' AND picked_at < ?)
                        ORDER BY job_id LIMIT 1""", (stale,)).fetchone()
    if not r:
        return {}
    conn.execute("UPDATE write_jobs SET status='active', picked_at=? WHERE job_id=?", (now(), r["job_id"]))
    conn.commit()
    return {"id": r["job_id"], "uid": r["uid"] or "", "text": r["text"], "label": r["label"] or ""}


def finish_write_job(conn, d):
    jid, ok = int(d.get("id", 0)), bool(d.get("ok"))
    r = conn.execute("SELECT * FROM write_jobs WHERE job_id=?", (jid,)).fetchone()
    if not r:
        return
    card = clean_uid(d.get("uid", "")) or r["uid"]
    err = str(d.get("error", ""))[:80]
    conn.execute("UPDATE write_jobs SET status=?, error=?, card_uid=?, done_at=? WHERE job_id=?",
                 ("done" if ok else "failed", "" if ok else err, card, now(), jid))
    if ok:
        conn.execute("UPDATE items SET tag_text=?, tag_status='text found', write_status='done', write_at=? "
                     "WHERE tag_uid=?", (r["text"], now(), card))
    else:
        conn.execute("UPDATE items SET write_status=?, write_at=? WHERE tag_uid=?", ("failed: " + err, now(), card))
    conn.commit()


def cancel_write_job(conn, jid):
    r = conn.execute("SELECT uid FROM write_jobs WHERE job_id=?", (int(jid),)).fetchone()
    conn.execute("UPDATE write_jobs SET status='cancelled' WHERE job_id=? AND status IN ('pending','active')", (int(jid),))
    if r and r["uid"]:
        conn.execute("UPDATE items SET write_status=NULL WHERE tag_uid=? AND write_status='pending'", (r["uid"],))
    conn.commit()


def write_jobs(conn, limit=12):
    return rows(conn.execute("SELECT * FROM write_jobs ORDER BY job_id DESC LIMIT ?", (limit,)))


def cancel_write(conn, uid):
    uid = clean_uid(uid)
    conn.execute("UPDATE write_jobs SET status='cancelled' WHERE uid=? AND status IN ('pending','active')", (uid,))
    conn.execute("UPDATE items SET write_status=NULL, write_text=NULL WHERE tag_uid=?", (uid,))
    conn.commit()


def tag_info(conn, uid):
    r = conn.execute("SELECT * FROM items WHERE tag_uid=?", (clean_uid(uid),)).fetchone()
    if not r:
        return {"known": False}
    return {"known": True, "name": r["item_name"], "type": r["item_type"]}


def tag_report(conn, d):
    """The reader tells what it found inside a tag, and the result of a write."""
    uid = clean_uid(d.get("uid", ""))
    if "text" in d or "status" in d:
        conn.execute("UPDATE items SET tag_text=?, tag_status=? WHERE tag_uid=?",
                     (str(d.get("text", ""))[:60], str(d.get("status", ""))[:20], uid))
    if "write_ok" in d:
        if d["write_ok"]:
            conn.execute("UPDATE items SET write_status='done', write_at=?, tag_text=COALESCE(?, write_text), "
                         "tag_status='text found' WHERE tag_uid=?", (now(), d.get("written"), uid))
        else:
            conn.execute("UPDATE items SET write_status=?, write_at=? WHERE tag_uid=?",
                         ("failed: " + str(d.get("error", "unknown"))[:60], now(), uid))
    conn.commit()


def delete_member(conn, uid):
    conn.execute("DELETE FROM members WHERE card_uid=?", (clean_uid(uid),))
    conn.commit()


def delete_item(conn, uid):
    conn.execute("DELETE FROM items WHERE tag_uid=?", (clean_uid(uid),))
    conn.commit()


def reset_all(conn):
    """Delete every student, instrument, visit and event (the tables stay, empty)."""
    for t in ("txn_items", "transactions", "events", "items", "members", "nodes", "write_jobs"):
        conn.execute("DELETE FROM %s" % t)
    conn.execute("DELETE FROM sqlite_sequence")
    conn.commit()
