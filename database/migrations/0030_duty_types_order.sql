-- Duty types get an order of their own, so an Admin can drag the duty
-- lists into the order they want (mobile Sunday view); everything that
-- lists duty types follows it. Existing ones start in name order.
ALTER TABLE duty_types ADD COLUMN sort_order INT NOT NULL DEFAULT 0;
UPDATE duty_types d SET sort_order = o.n
FROM (SELECT id, ROW_NUMBER() OVER (ORDER BY name) AS n FROM duty_types) o
WHERE d.id = o.id;
