-- task-129 AUTO-REPLACE rollback: restore the legacy one-row-per-owner schema.
--
-- !! READ FIRST !!
-- The old schema can store only ONE row per owner.  If a character saved records
-- for several classes, the rollback keeps the CURRENT row (state 1/2) when there
-- is one, otherwise the lowest-class archive, and deletes the other rows from
-- `mercenary`.  Every row is first copied verbatim into `mercenary_pre_rollback`
-- (no generated column), so nothing is unrecoverable.  For full fidelity also
-- keep a pre-migration mysqldump.
--
-- Use this only together with a MapServer build that expects the old schema
-- (pre-task-129).  Running it against a DB that is already legacy is a no-op
-- (the snapshot table is still refreshed with INSERT IGNORE).
--
-- Usage: mysql -h127.0.0.1 -P<port> -uroot <db> < mercenary-rollback-auto-replace.sql

CREATE TABLE IF NOT EXISTS mercenary_pre_rollback (
  owner_name       VARCHAR(32)      NOT NULL,
  owner_char_id    INT              NOT NULL DEFAULT 0,
  merc_class       TINYINT UNSIGNED NOT NULL DEFAULT 1,
  name             VARCHAR(32)      NOT NULL DEFAULT '',
  level            INT              NOT NULL DEFAULT 1,
  exp              BIGINT           NOT NULL DEFAULT 0,
  state            TINYINT          NOT NULL DEFAULT 0,
  mode             TINYINT          NOT NULL DEFAULT 0,
  hp               INT              NOT NULL DEFAULT 0,
  eq1              INT              NOT NULL DEFAULT 0,
  eq2              INT              NOT NULL DEFAULT 0,
  eq3              INT              NOT NULL DEFAULT 0,
  eq4              INT              NOT NULL DEFAULT 0,
  eq5              INT              NOT NULL DEFAULT 0,
  eq6              INT              NOT NULL DEFAULT 0,
  eq7              INT              NOT NULL DEFAULT 0,
  eq8              INT              NOT NULL DEFAULT 0,
  created_at       DATETIME         NULL,
  updated_at       DATETIME         NULL,
  dismissed_at     DATETIME         NULL,
  PRIMARY KEY (owner_name, merc_class)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

INSERT IGNORE INTO mercenary_pre_rollback
  (owner_name, owner_char_id, merc_class, name, level, exp, state, mode, hp,
   eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8, created_at, updated_at, dismissed_at)
SELECT owner_name, owner_char_id, merc_class, name, level, exp, state, mode, hp,
       eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8, created_at, updated_at, dismissed_at
  FROM mercenary;

DROP PROCEDURE IF EXISTS merc_rollback_auto_replace;
DELIMITER //
CREATE PROCEDURE merc_rollback_auto_replace()
BEGIN
  DECLARE v_pk INT DEFAULT 0;
  DECLARE v_col INT DEFAULT 0;
  DECLARE v_idx INT DEFAULT 0;

  SELECT COUNT(*) INTO v_pk FROM information_schema.STATISTICS
   WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary'
     AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';
  IF v_pk > 0 THEN
    -- Keep one row per owner: the current (active/dead) row when present,
    -- otherwise the lowest-class archived row.  Snapshot above already has all.
    -- (Self-joins on mercenary avoid cross-collation temp-table comparisons
    -- when the legacy table uses a different utf8mb4 collation than the DB.)
    -- 1) owners with a current row: drop every archived row.
    DELETE m FROM mercenary m
      JOIN mercenary a ON a.owner_name = m.owner_name AND a.state IN (1,2)
      WHERE m.state NOT IN (1,2);
    -- 2) owners with only archives: keep the lowest class, drop the rest.
    DELETE m FROM mercenary m
      JOIN mercenary k ON k.owner_name = m.owner_name AND k.merc_class < m.merc_class
      WHERE m.state NOT IN (1,2) AND k.state NOT IN (1,2);

    SELECT COUNT(*) INTO v_col FROM information_schema.COLUMNS
     WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND COLUMN_NAME='active_owner';
    SELECT COUNT(*) INTO v_idx FROM information_schema.STATISTICS
     WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary'
       AND INDEX_NAME='uniq_merc_active_owner';
    IF v_idx > 0 THEN
      ALTER TABLE mercenary DROP INDEX uniq_merc_active_owner;
    END IF;
    IF v_col > 0 THEN
      ALTER TABLE mercenary DROP COLUMN active_owner;
    END IF;
    ALTER TABLE mercenary DROP PRIMARY KEY, ADD PRIMARY KEY (owner_name);
  END IF;
END//
DELIMITER ;
CALL merc_rollback_auto_replace();
DROP PROCEDURE IF EXISTS merc_rollback_auto_replace;

-- Verification:
--   SHOW CREATE TABLE mercenary;   -- PRIMARY KEY (owner_name), no active_owner
--   SELECT * FROM mercenary_pre_rollback;  -- every row that existed before rollback
