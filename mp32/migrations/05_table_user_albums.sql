CREATE TABLE IF NOT EXISTS user_albums (
    user_id BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    album_id BIGINT NOT NULL REFERENCES albums(id) ON DELETE CASCADE,
    PRIMARY KEY (user_id, album_id)
);

CREATE INDEX IF NOT EXISTS idx_user_albums_album_id ON user_albums (album_id);