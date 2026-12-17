CREATE TABLE IF NOT EXISTS songs (
    -- ID
    id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,

    -- Public info
    album_id BIGINT NOT NULL REFERENCES albums(id) ON DELETE CASCADE,
    title VARCHAR(150) NOT NULL,
	track_n INTEGER NOT NULL,
    duration INTEGER NOT NULL CHECK (duration > 0),
	upload_date TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE UNIQUE INDEX IF NOT EXISTS songs_album_track_n_key ON songs (album_id, track_n);
