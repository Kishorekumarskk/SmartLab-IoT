#!/usr/bin/env python3
"""
server.py - the LAB SERVER that runs on your laptop.
  * REST API for the ESP32 node (sync, transactions, events)
  * Web dashboard for the lab in-charge (stock, who has what, register cards + item tags)

Run:   python server.py
Open:  http://localhost:5000        (or http://<laptop-ip>:5000 from a phone)
"""
import os

from flask import Flask, g, jsonify, render_template, request

import database as db

DB_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lab_inventory.db")
PORT = 5000

app = Flask(__name__)


def conn():
    """One database connection per web request, closed automatically afterwards."""
    if "db" not in g:
        g.db = db.connect(DB_PATH)
        db.init_db(g.db)
    return g.db


@app.teardown_appcontext
def close_db(_exc):
    c = g.pop("db", None)
    if c is not None:
        c.rollback()   # never leave a half-finished write holding the lock
        c.close()


# ====================================================== API used by the ESP32 node
@app.get("/api/node/sync")
def node_sync():
    c = conn()
    db.touch_node(c, request.args.get("node", "unknown"), request.remote_addr)
    return jsonify(db.node_sync(c))


@app.post("/api/node/transaction")
def node_transaction():
    d = request.get_json(silent=True) or {}
    need = ["node", "local_id", "uid", "type", "wanted", "tags"]
    missing = [k for k in need if k not in d]
    if missing:
        return jsonify({"ok": False, "error": "missing " + ", ".join(missing)}), 400
    c = conn()
    db.touch_node(c, d["node"], request.remote_addr)
    is_new, member, tags = db.record_transaction(c, d)
    print("[TXN]", "new" if is_new else "duplicate", d["type"], "typed", d["wanted"],
          "scanned", len(d["tags"]), "->", d.get("status"))
    return jsonify({"ok": True, "new": is_new, "member": member, "tags": tags})


@app.post("/api/node/event")
def node_event():
    d = request.get_json(silent=True) or {}
    if "type" not in d:
        return jsonify({"ok": False, "error": "missing type"}), 400
    c = conn()
    db.touch_node(c, d.get("node", "unknown"), request.remote_addr)
    db.log_event(c, d.get("node"), d["type"], d.get("detail", ""), d.get("uid", ""),
                 int(d.get("age_s", -1)))
    print("[EVENT]", d["type"], d.get("detail", ""))
    return jsonify({"ok": True})


@app.get("/api/node/tag")
def node_tag_get():
    """Reader asks about one tag right after it is tapped: fresh name + any text waiting to be written."""
    c = conn()
    db.touch_node(c, request.args.get("node", "unknown"), request.remote_addr)
    return jsonify(db.tag_info(c, request.args.get("uid", "")))


@app.get("/api/node/job")
def node_job():
    """Reader polls this every 2 s while idle: did the lists change (ver)? Is text waiting to be written?"""
    c = conn()
    db.touch_node(c, request.args.get("node", "unknown"), request.remote_addr)
    job = db.next_write_job(c)
    job["ver"] = db.data_version(c)
    return jsonify(job)


@app.post("/api/node/job")
def node_job_done():
    d = request.get_json(silent=True) or {}
    db.finish_write_job(conn(), d)
    print("[WRITE] job", d.get("id"), "->", d.get("uid"), "OK" if d.get("ok") else "FAILED: " + str(d.get("error")))
    return jsonify({"ok": True})


@app.post("/api/node/tag")
def node_tag_report():
    d = request.get_json(silent=True) or {}
    db.tag_report(conn(), d)
    if "write_ok" in d:
        print("[WRITE]", d.get("uid"), "OK" if d["write_ok"] else "FAILED: " + str(d.get("error")))
    return jsonify({"ok": True})


# ====================================================== dashboard pages + data
@app.get("/")
def home():
    return render_template("dashboard.html")


@app.get("/api/summary")
def api_summary():
    c = conn()
    one = lambda q: c.execute(q).fetchone()[0] or 0
    node = c.execute("SELECT * FROM nodes ORDER BY last_seen DESC LIMIT 1").fetchone()
    return jsonify({
        "items_in": one("SELECT COUNT(*) FROM items WHERE status='IN'"),
        "items_out": one("SELECT COUNT(*) FROM items WHERE status='OUT'"),
        "items_total": one("SELECT COUNT(*) FROM items"),
        "partial": one("SELECT COUNT(*) FROM transactions WHERE status='PARTIAL'"),
        "transactions_today": one("SELECT COUNT(*) FROM transactions "
                                  "WHERE date(timestamp)=date('now','localtime')"),
        "members": one("SELECT COUNT(*) FROM members"),
        "node": dict(node) if node else None,
        "server_time": db.now(),
        "loan_hours": float(db.get_settings(c)["loan_hours"]),
    })


@app.post("/api/settings")
def api_settings():
    """Save dashboard settings on the server, so every browser counts overdue loans the same way."""
    d = request.get_json(silent=True) or {}
    try:
        hours = float(d.get("loan_hours", 0))
    except (TypeError, ValueError):
        hours = 0
    if not 0 < hours <= 24 * 60:
        return jsonify({"ok": False, "error": "Use a loan limit between 1 hour and 60 days"}), 400
    db.set_setting(conn(), "loan_hours", hours)
    return jsonify({"ok": True, "loan_hours": hours})


@app.get("/api/stock")
def api_stock():
    """Stock per item type: how many in the lab, how many borrowed."""
    return jsonify(db.rows(conn().execute(
        """SELECT item_type, COUNT(*) AS total, SUM(status='IN') AS in_lab,
                  SUM(status='OUT') AS out FROM items GROUP BY item_type ORDER BY item_type""")))


@app.get("/api/items")
def api_items():
    return jsonify(db.rows(conn().execute(
        """SELECT i.*, m.student_name AS holder_name FROM items i
           LEFT JOIN members m ON m.card_uid = i.holder_uid
           ORDER BY i.item_type, i.item_name""")))


@app.get("/api/members")
def api_members():
    return jsonify(db.rows(conn().execute(
        "SELECT m.*, %s AS holding FROM members m ORDER BY student_name" % db.HOLDING)))


@app.get("/api/transactions")
def api_transactions():
    limit = int(request.args.get("limit", 50))
    q = """SELECT t.*, m.student_name,
                  (SELECT GROUP_CONCAT(COALESCE(i.item_name, x.item_name, x.tag_uid), ', ') FROM txn_items x
                   LEFT JOIN items i ON i.tag_uid = x.tag_uid WHERE x.trans_id = t.trans_id) AS item_list
           FROM transactions t LEFT JOIN members m ON m.card_uid = t.card_uid
           ORDER BY t.trans_id DESC LIMIT ?"""
    return jsonify(db.rows(conn().execute(q, (limit,))))


@app.get("/api/alerts")
def api_alerts():
    c = conn()
    partial = db.rows(c.execute(
        """SELECT t.*, m.student_name FROM transactions t
           LEFT JOIN members m ON m.card_uid = t.card_uid
           WHERE t.status='PARTIAL' ORDER BY t.trans_id DESC"""))
    events = db.rows(c.execute("SELECT * FROM events ORDER BY event_id DESC LIMIT 30"))
    unknown = db.rows(c.execute(
        """SELECT card_uid, MAX(timestamp) AS last_seen, COUNT(*) AS taps FROM events
           WHERE event_type IN ('UNKNOWN_CARD','UNKNOWN_TAG') AND card_uid <> ''
             AND card_uid NOT IN (SELECT card_uid FROM members)
             AND card_uid NOT IN (SELECT tag_uid FROM items)
           GROUP BY card_uid ORDER BY last_seen DESC LIMIT 15"""))
    return jsonify({"partial": partial, "events": events, "unknown": unknown})


# ====================================================== admin actions
@app.post("/api/members")
def api_add_member():
    d = request.get_json(silent=True) or {}
    uid, name = d.get("uid", "").strip(), d.get("name", "").strip()
    if not uid or not name:
        return jsonify({"ok": False, "error": "Card UID and name are required"}), 400
    try:
        db.add_member(conn(), uid, name, d.get("reg", "").strip(), int(d.get("quota") or 5))
    except ValueError as e:
        return jsonify({"ok": False, "error": str(e)}), 400
    return jsonify({"ok": True})


@app.post("/api/items")
def api_add_item():
    d = request.get_json(silent=True) or {}
    uid, item_type = d.get("uid", "").strip(), d.get("type", "").strip()
    if not uid or not item_type:
        return jsonify({"ok": False, "error": "Tag UID and item type are required"}), 400
    try:
        name = db.add_item(conn(), uid, item_type, d.get("name", "").strip())
    except ValueError as e:
        return jsonify({"ok": False, "error": str(e)}), 400
    return jsonify({"ok": True, "name": name})


@app.post("/api/items/update")
def api_update_item():
    """Rename an instrument and (optionally) ask the reader to write its kind into the tag."""
    d = request.get_json(silent=True) or {}
    try:
        name = db.update_item(conn(), d.get("uid", ""), d.get("type", ""), d.get("name", "").strip(),
                              bool(d.get("write", True)), d.get("write_text", ""))
    except ValueError as e:
        return jsonify({"ok": False, "error": str(e)}), 400
    return jsonify({"ok": True, "name": name})


@app.post("/api/write")
def api_write():
    """Write this text into a card: a specific UID, or whatever card is tapped next (uid empty)."""
    d = request.get_json(silent=True) or {}
    try:
        jid = db.add_write_job(conn(), d.get("uid", ""), d.get("text", ""), d.get("label", ""))
    except ValueError as e:
        return jsonify({"ok": False, "error": str(e)}), 400
    return jsonify({"ok": True, "id": jid})


@app.get("/api/write/jobs")
def api_write_jobs():
    return jsonify(db.write_jobs(conn()))


@app.post("/api/write/cancel")
def api_write_cancel():
    db.cancel_write_job(conn(), (request.get_json(silent=True) or {}).get("id", 0))
    return jsonify({"ok": True})


@app.post("/api/items/cancel-write")
def api_cancel_write():
    db.cancel_write(conn(), (request.get_json(silent=True) or {}).get("uid", ""))
    return jsonify({"ok": True})


@app.post("/api/members/delete")
def api_delete_member():
    uid = (request.get_json(silent=True) or {}).get("uid", "")
    db.delete_member(conn(), uid)
    print("[DELETE] student card", uid)
    return jsonify({"ok": True})


@app.post("/api/items/delete")
def api_delete_item():
    uid = (request.get_json(silent=True) or {}).get("uid", "")
    db.delete_item(conn(), uid)
    print("[DELETE] item tag", uid)
    return jsonify({"ok": True})


@app.post("/api/admin/reset")
def api_reset():
    if (request.get_json(silent=True) or {}).get("confirm") != "DELETE EVERYTHING":
        return jsonify({"ok": False, "error": "Confirmation text missing"}), 400
    db.reset_all(conn())
    print("[RESET] all data deleted")
    return jsonify({"ok": True})


@app.post("/api/review/<int:trans_id>")
def api_review(trans_id):
    note = (request.get_json(silent=True) or {}).get("note", "Checked by lab admin")
    c = conn()
    c.execute("UPDATE transactions SET status='REVIEWED', review_note=? WHERE trans_id=?",
              (note, trans_id))
    c.commit()
    return jsonify({"ok": True})


if __name__ == "__main__":
    with app.app_context():
        conn()
    print("Lab server ready. Database:", DB_PATH)
    print("Dashboard: http://localhost:%d   (ESP32 talks to http://<this-laptop-ip>:%d)" % (PORT, PORT))
    app.run(host="0.0.0.0", port=PORT, debug=False)
