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

-- 5. More accounts, so search and friendships have something to work with.
INSERT INTO users (name, username, email, password_hash)
VALUES
    ('Ada Lovelace', 'ada', 'ada@example.com', '$2a$10$ieHcWvCJ3nD132HQvZmQLe10bovCnjr7Z6kF.IY02K6d78mW.SUqC'),
    ('Grace Hopper', 'grace', 'grace@example.com', '$2a$10$LKCjjXCIpel3O2bmBT8qL.0xeUZ/ywOPvY/dRgNqTRyMZakST4Tka')
ON CONFLICT (username) DO NOTHING;

-- 6. One pending request (ada asked tester) and one accepted friendship (grace).
INSERT INTO friendships (user_a, user_b, status, requested_by)
SELECT LEAST(t.id, a.id), GREATEST(t.id, a.id), 'pending', a.id
FROM users t, users a
WHERE t.username = 'tester' AND a.username = 'ada'
ON CONFLICT (user_a, user_b) DO NOTHING;

INSERT INTO friendships (user_a, user_b, status, requested_by)
SELECT LEAST(t.id, g.id), GREATEST(t.id, g.id), 'accepted', g.id
FROM users t, users g
WHERE t.username = 'tester' AND g.username = 'grace'
ON CONFLICT (user_a, user_b) DO NOTHING;

-- 7. The request is also announced in its recipient's inbox.
INSERT INTO notifications (user_id, actor_id, type, payload)
SELECT t.id, a.id, 'friend_request', jsonb_build_object('username', a.username)
FROM users t, users a
WHERE t.username = 'tester' AND a.username = 'ada'
  AND NOT EXISTS (
      SELECT 1 FROM notifications n
      WHERE n.user_id = t.id AND n.actor_id = a.id AND n.type = 'friend_request'
  );

-- 8. A small conversation between two friends, with real timestamps.
INSERT INTO messages (sender_id, recipient_id, body, created_at)
SELECT s.id, r.id, v.body, v.created_at
FROM (VALUES
    ('grace', 'tester', 'Hey, did you get the new album?', TIMESTAMPTZ '2026-01-01 10:00:00+00'),
    ('tester', 'grace', 'Yes, it synced to the ESP32 last night.', TIMESTAMPTZ '2026-01-01 10:01:00+00'),
    ('grace', 'tester', 'Nice, let us listen this weekend.', TIMESTAMPTZ '2026-01-01 10:02:00+00')
) AS v(sender, recipient, body, created_at)
JOIN users s ON s.username = v.sender
JOIN users r ON r.username = v.recipient
WHERE NOT EXISTS (
    SELECT 1 FROM messages m
    WHERE m.sender_id = s.id AND m.recipient_id = r.id AND m.body = v.body
)
ORDER BY v.created_at;