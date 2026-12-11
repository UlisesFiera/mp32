-- Local development fixtures. This file is not a migration: it only adds data
-- that is useful to test endpoints by hand. It is safe to run many times
-- because every INSERT ignores rows that already exist.

-- 1. A known account. Username "tester", password "test1234".
--    The hash is bcrypt cost 10, the same cost the Go backend uses.
INSERT INTO users (name, username, email, password_hash)
VALUES (
    'Test User',
    'tester',
    'tester@example.com',
    '$2a$10$sjtHGji3M73pm4AMm.iBd.hTokXsDv3GBJ7zZjqNwEMOhQKFC7uZa'
)
ON CONFLICT (username) DO NOTHING;

-- 2. Factory catalogue: the albums every deployment ships with.
INSERT INTO albums (serial_number, title, creator, release_date)
VALUES
    ('ALB-0001', 'Kind of Blue', 'Miles Davis', DATE '1959-08-17'),
    ('ALB-0002', 'The Köln Concert', 'Keith Jarrett', DATE '1975-01-24')
ON CONFLICT (serial_number) DO NOTHING;

-- 3. Songs, resolved through the album serial number so no id is hardcoded.
INSERT INTO songs (album_id, title, track_n, duration)
SELECT a.id, v.title, v.track_n, v.duration
FROM albums a
JOIN (VALUES
    ('ALB-0001', 'So What', 1, 545),
    ('ALB-0001', 'Freddie Freeloader', 2, 589),
    ('ALB-0001', 'Blue in Green', 3, 337),
    ('ALB-0002', 'Part I', 1, 1608),
    ('ALB-0002', 'Part IIa', 2, 930)
) AS v(serial_number, title, track_n, duration)
    ON v.serial_number = a.serial_number
ON CONFLICT (album_id, track_n) DO NOTHING;

-- 4. Give the test account the whole catalogue.
INSERT INTO user_albums (user_id, album_id)
SELECT u.id, a.id
FROM users u
CROSS JOIN albums a
WHERE u.username = 'tester'
ON CONFLICT (user_id, album_id) DO NOTHING;
