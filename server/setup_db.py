#!/usr/bin/env python3
"""
setup_db.py - creates lab_inventory.db.
    python setup_db.py          -> empty tables
    python setup_db.py --demo   -> adds sample data so you can try the dashboard without the node
"""
import sys

import database as db
from server import DB_PATH

c = db.connect(DB_PATH)
db.init_db(c)
print("Database ready:", DB_PATH)

if "--demo" in sys.argv:
    db.add_member(c, "AA000001", "Pranav Achudha S", "BL.EN.U4CSE23042")
    db.add_member(c, "AA000002", "Kishore Kumar S", "BL.EN.U4CSE23232")
    db.add_member(c, "AA000003", "Sahith Yeluguri", "BL.EN.U4CSE23066")
    db.add_member(c, "AA000004", "Jishwanth Sai Satwik", "BL.EN.U4CSE23049")
    tags = {"Arduino Uno": 3, "HC-SR04 Ultrasonic": 3, "SG90 Servo": 2, "IR Sensor": 2}
    n = 0
    for kind, count in tags.items():
        for _ in range(count):
            n += 1
            db.add_item(c, "D0%06X" % n, kind)
    base = {"node": "lab-node-01", "age_s": 0}
    db.record_transaction(c, dict(base, local_id="demo-1", uid="AA000001", type="BORROW",
                                  wanted=2, tags=["D0000001", "D0000004"], status="OK"))
    db.record_transaction(c, dict(base, local_id="demo-2", uid="AA000002", type="BORROW",
                                  wanted=3, tags=["D0000007", "D0000002"], status="PARTIAL"))
    db.log_event(c, "lab-node-01", "UNKNOWN_CARD", "Card/tag 7A33C1D0 is not registered", "7A33C1D0")
    db.log_event(c, "lab-node-01", "PARTIAL_SCAN",
                 "BORROW Kishore Kumar S: typed 3, scanned 2", "AA000002")
    db.touch_node(c, "lab-node-01", "192.168.137.57")
    print("Demo data added.")
