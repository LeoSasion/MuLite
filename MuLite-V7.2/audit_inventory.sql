-- MuLite V7.2, read-only. Run before upgrading or allowing logins.
-- The returned slot is zero-based. An empty result means no retired IDs were found.
WITH RECURSIVE slots AS (
 SELECT 0 AS pos UNION ALL SELECT pos+1 FROM slots WHERE pos<191
), inventories AS (
 SELECT 'Character' AS origin, AccountID AS owner_id, Name AS label, Inventory AS payload FROM `Character`
 UNION ALL SELECT 'warehouse', AccountID, '', Items FROM `warehouse`
 UNION ALL SELECT 'ExtWarehouse', AccountID, CAST(Number AS CHAR), Items FROM `ExtWarehouse`
 UNION ALL SELECT 'DefaultClassType', '', CAST(Class AS CHAR), Inventory FROM `DefaultClassType`
), entries AS (
 SELECT origin, owner_id, label, pos, SUBSTRING(payload, 10*pos+1, 10) AS entry_bytes
 FROM inventories JOIN slots ON OCTET_LENGTH(payload)>=10*(pos+1)
), decoded AS (
 SELECT origin, owner_id, label, pos, ORD(SUBSTRING(entry_bytes,1,1))
   + 2*(ORD(SUBSTRING(entry_bytes,8,1)) & 128)
   + 32*(ORD(SUBSTRING(entry_bytes,10,1)) & 240) AS item_id
 FROM entries
)
SELECT origin, owner_id, label, pos, item_id FROM decoded WHERE item_id IN (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 32, 33, 34, 35, 36, 37, 38, 39, 40, 64, 65, 66, 67, 72, 96, 97, 98, 99, 100, 101, 102, 103, 104, 128, 129, 130, 131, 132, 136, 137, 138, 139, 140, 160, 161, 162, 163, 164, 7120)
ORDER BY origin, owner_id, label, pos;
