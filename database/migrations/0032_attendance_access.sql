-- Sunday attendance and offering become a section in Settings > Access
-- Rights ('attendance'): view = open the Attendance page and see the counts
-- and offering, create = record a Sunday, update = change a recorded one,
-- delete = remove one. Until now the Ushering team (any team whose name
-- mentions "usher" or "huissier") could record and change, and only Admins
-- could delete; those teams get that as rules here, so nothing changes
-- until an Admin changes it.
ALTER TABLE access_rules DROP CONSTRAINT access_rules_section_check;
ALTER TABLE access_rules ADD CONSTRAINT access_rules_section_check
    CHECK (section IN ('reports', 'songs', 'inventory', 'taxonomy', 'feedback', 'settings', 'attendance'));

INSERT INTO access_rules (subject_kind, subject_id, section, can_view, can_create, can_update, can_delete)
SELECT 'team', id, 'attendance', true, true, true, false
FROM teams
WHERE name ILIKE '%usher%' OR name ILIKE '%huissier%'
ON CONFLICT (subject_kind, subject_id, section) DO NOTHING;
