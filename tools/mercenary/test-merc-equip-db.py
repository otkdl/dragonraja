#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""task-170 (MERC-EQUIP) -- SQL-shape test against the ISOLATED quick8 MySQL.

Only talks to 127.0.0.1:13306 (the task-43 isolated quick8 MySQL, root/no
password) and works inside its own throw-away database `merc_equip_test_t170`
(dropped at the end).  It never touches the shared 3306 server or the
`dragonraja*` databases.

What is covered:
  * the exact single multi-table UPDATE shape used by
    DbSaveEquipAndInventory() (MercenaryManager.cpp): mercenary.eq1..eq8 + hp +
    updated_at together with chr_info.inventory as a hex BLOB literal;
  * 2016-byte inventory round trip (72 x 28-byte ItemAttr cells) read back
    with HEX() and compared byte-for-byte;
  * equip (bag cell -> eq1), replace (old slot attr swapped back into the
    source bag cell), unequip (eq1 -> empty bag cell), no-match rejection,
    and the 0-affected-rows no-op behaviour that the C++ code now short-circuits.

Usage: python tools/mercenary/test-merc-equip-db.py
Exit 0 = all PASS.  Requires D:\\MySQL\\mysql\\bin\\mysql.exe and the isolated
quick8 MySQL on 13306 to be running.
"""
from __future__ import unicode_literals
import os
import struct
import subprocess
import sys

MYSQL = r"D:\MySQL\mysql\bin\mysql.exe"
PORT = "13306"
HOST = "127.0.0.1"
DB = "merc_equip_test_t170"
ITEMATTR_SIZE = 28
INV_CELLS = 3 * 3 * 8

passes = 0
fails = 0


def check(ok, cid, what):
    global passes, fails
    if ok:
        passes += 1
        print("PASS %s %s" % (cid, what))
    else:
        fails += 1
        print("FAIL %s %s" % (cid, what))


def cell(item_no, attr=None):
    """ItemAttr: short item_no (+2 pad) + unsigned int attr[6] = 28 bytes."""
    if attr is None:
        attr = [0] * 6
    return struct.pack("<hH6I", item_no, 0, *attr)


def make_inv(cells):
    buf = bytearray(INV_CELLS * ITEMATTR_SIZE)
    for (p, r, c), val in cells.items():
        off = ((p * 3 + r) * 8 + c) * ITEMATTR_SIZE
        buf[off:off + ITEMATTR_SIZE] = val
    return bytes(buf)


def cell_at(inv, p, r, c):
    off = ((p * 3 + r) * 8 + c) * ITEMATTR_SIZE
    return inv[off:off + ITEMATTR_SIZE]


def mysql(sql, database=None):
    args = [MYSQL, "--host=" + HOST, "--port=" + PORT, "--user=root",
            "--connect-timeout=5", "--batch", "--skip-column-names",
            "--default-character-set=utf8mb4"]
    if database:
        args.append("--database=" + database)
    p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE)
    out, err = p.communicate(sql.encode("utf-8"))
    out = out.decode("utf-8", "replace").strip()
    err = err.decode("utf-8", "replace").strip()
    if p.returncode != 0:
        raise RuntimeError("mysql failed (%d): %s\nSQL: %s" % (p.returncode, err, sql[:500]))
    return out


def rows(sql, database=DB):
    out = mysql(sql, database)
    return [ln.split("\t") for ln in out.splitlines() if ln != ""]


def save_sql(owner, cls, row, inv):
    """Mirror of DbSaveEquipAndInventory()'s single UPDATE statement."""
    hexs = inv.hex().upper()
    return (
        "UPDATE mercenary m JOIN chr_info c ON c.name='%s' SET "
        "m.eq1=%d, m.eq2=%d, m.eq3=%d, m.eq4=%d, m.eq5=%d, m.eq6=%d, m.eq7=%d, m.eq8=%d, "
        "m.hp=%d, m.updated_at=NOW(), c.inventory=0x%s "
        "WHERE m.owner_name='%s' AND m.merc_class=%d AND m.state IN (1,2) AND c.name='%s';"
        % (owner, row[0], row[1], row[2], row[3], row[4], row[5], row[6], row[7],
           row[8], hexs, owner, cls, owner))


def apply_save(owner, cls, row, inv):
    out = mysql(save_sql(owner, cls, row, inv) + "\nSELECT ROW_COUNT();", DB)
    return int(out.splitlines()[-1])


def state():
    m = rows("SELECT eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8,hp FROM mercenary WHERE owner_name='Rei' AND merc_class=1;")[0]
    eq = [int(x) for x in m[:8]]
    hp = int(m[8])
    invhex = rows("SELECT HEX(inventory) FROM chr_info WHERE name='Rei';")[0][0]
    return eq, hp, bytes.fromhex(invhex)


def main():
    if not os.path.exists(MYSQL):
        print("SKIP mysql client not found: " + MYSQL)
        return 2
    mysql("DROP DATABASE IF EXISTS %s; CREATE DATABASE %s CHARACTER SET utf8mb4;" % (DB, DB))
    try:
        mysql(
            "CREATE TABLE chr_info (name VARCHAR(64) NOT NULL PRIMARY KEY, inventory BLOB) ENGINE=InnoDB;"
            "CREATE TABLE mercenary (owner_name VARCHAR(32) NOT NULL, merc_class TINYINT UNSIGNED NOT NULL, "
            "state TINYINT NOT NULL DEFAULT 0, hp INT NOT NULL DEFAULT 0, "
            "eq1 INT NOT NULL DEFAULT 0, eq2 INT NOT NULL DEFAULT 0, eq3 INT NOT NULL DEFAULT 0, eq4 INT NOT NULL DEFAULT 0, "
            "eq5 INT NOT NULL DEFAULT 0, eq6 INT NOT NULL DEFAULT 0, eq7 INT NOT NULL DEFAULT 0, eq8 INT NOT NULL DEFAULT 0, "
            "updated_at DATETIME NULL, PRIMARY KEY (owner_name, merc_class)) ENGINE=InnoDB;", DB)

        A = cell(6144)              # weapon (equipped to eq1)
        A_ATTR = [1, 2, 3, 4, 5, 6]
        A = cell(6144, A_ATTR)
        B = cell(8057, [7, 8, 9, 10, 11, 12])   # new armor for eq4
        OLD = cell(8052, [21, 22, 23, 24, 25, 26])  # old armor currently in eq4

        # initial state: bag cell (0,1,2) = A; bag (0,0,0) = B; eq4 = OLD; hp 120
        inv0 = make_inv({(0, 1, 2): A, (0, 0, 0): B})
        mysql("INSERT INTO chr_info (name, inventory) VALUES ('Rei', 0x%s);" % inv0.hex().upper(), DB)
        mysql("INSERT INTO mercenary (owner_name, merc_class, state, hp, eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8) "
              "VALUES ('Rei', 1, 1, 120, 0,0,0,8052,0,0,0,0);", DB)
        eq, hp, inv = state()
        check(eq == [0, 0, 0, 8052, 0, 0, 0, 0] and hp == 120 and inv == inv0,
              "D01", "initial two-table state (bag 2016B blob + merc eq4=8052)")

        # ---- equip A -> eq1: bag cell (0,1,2) becomes empty, eq1=6144 -----
        inv1 = make_inv({(0, 0, 0): B})
        new_eq = [6144, 0, 0, 8052, 0, 0, 0, 0]
        rc = apply_save("Rei", 1, new_eq + [120], inv1)
        eq, hp, inv = state()
        check(rc >= 1 and eq == new_eq and hp == 120 and inv == inv1,
              "D02", "equip: single UPDATE sets eq1=6144 + clears bag (0,1,2) + inventory blob exact (affected rows=%d, 1 per table)" % rc)
        check(len(inv) == 2016 and cell_at(inv, 0, 1, 2) == b"\x00" * 28,
              "D03", "2016-byte inventory blob round-trips; source cell zeroed")
        check(len(mysql("SELECT HEX(inventory) FROM chr_info WHERE name='Rei';", DB)) == 4032,
              "D04", "blob read back as 4032 hex chars")

        # ---- replace eq4: B -> eq4, old attr OLD returns to B's source cell (0,0,0)
        inv2 = make_inv({(0, 0, 0): OLD})
        new_eq = [6144, 0, 0, 8057, 0, 0, 0, 0]
        rc = apply_save("Rei", 1, new_eq + [120], inv2)
        eq, hp, inv = state()
        check(rc >= 1 and eq == new_eq and inv == inv2 and cell_at(inv, 0, 0, 0) == OLD,
              "D05", "replace: eq4=8057 and old armor attr (with its 6 attr ints) swapped back to source bag cell")
        check(struct.unpack("<hH6I", cell_at(inv, 0, 0, 0)) == (8052, 0, 21, 22, 23, 24, 25, 26),
              "D06", "returned old item's full 28-byte ItemAttr (durability/rare/...) preserved in blob")

        # ---- no-op: rerun the identical UPDATE -> 0 affected rows ------------
        rc = apply_save("Rei", 1, new_eq + [120], inv2)
        check(rc == 0, "D07", "identical UPDATE affects 0 rows (why C++ short-circuits identical swaps before SQL)")

        # ---- unequip A: eq1 -> first empty bag cell (1,0,0) ------------------
        inv3 = make_inv({(0, 0, 0): OLD, (1, 0, 0): A})
        new_eq = [0, 0, 0, 8057, 0, 0, 0, 0]
        rc = apply_save("Rei", 1, new_eq + [120], inv3)
        eq, hp, inv = state()
        check(rc >= 1 and eq == new_eq and inv == inv3 and cell_at(inv, 1, 0, 0) == A,
              "D08", "unequip: eq1=0 and A (with attrs) lands in empty cell (1,0,0)")
        check(struct.unpack("<hH6I", cell_at(inv, 1, 0, 0)) == (6144, 0, 1, 2, 3, 4, 5, 6),
              "D09", "unequipped weapon's full ItemAttr preserved")

        # ---- wrong state (archived/dead row not in (1,2)): 0 rows, no change --
        before_eq, before_hp, before_inv = state()
        mysql("UPDATE mercenary SET state=0 WHERE owner_name='Rei' AND merc_class=1;", DB)
        invx = make_inv({(0, 0, 0): OLD})
        rc = apply_save("Rei", 1, [9999, 0, 0, 0, 0, 0, 0, 0, 1], invx)
        eq, hp, inv = state()
        check(rc == 0 and eq == before_eq and inv == before_inv,
              "D10", "state not in (1,2): 0 rows changed, neither eq nor inventory touched")
        mysql("UPDATE mercenary SET state=1 WHERE owner_name='Rei' AND merc_class=1;", DB)

        # ---- wrong class / wrong owner: 0 rows, no change ---------------------
        before_eq, before_hp, before_inv = state()
        rc = apply_save("Rei", 2, [1, 0, 0, 0, 0, 0, 0, 0, 1], invx)
        check(rc == 0 and state()[0] == before_eq and state()[2] == before_inv,
              "D11", "wrong merc_class: 0 rows changed, no cross-class write")
        rc = apply_save("Nobody", 1, [1, 0, 0, 0, 0, 0, 0, 0, 1], invx)
        check(rc == 0 and state()[0] == before_eq and state()[2] == before_inv,
              "D12", "unknown owner: 0 rows changed, no partial write")
    finally:
        try:
            mysql("DROP DATABASE IF EXISTS %s;" % DB)
        except Exception as e:
            sys.stderr.write("cleanup warning: %s\n" % e)

    print("\nMercenaryEquip DBSQL test: %d passed, %d failed" % (passes, fails))
    if fails:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
