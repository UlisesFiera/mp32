
CREATE TABLE IF NOT EXISTS users (
    -- ID
    id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,

    -- Private info
    level VARCHAR(10) NOT NULL DEFAULT 'client'
        CHECK (level IN ('admin', 'client')),

    email VARCHAR(255) NOT NULL UNIQUE,
    phone VARCHAR(30) UNIQUE,
    password_hash TEXT NOT NULL,

    -- Public info
    status VARCHAR(10) NOT NULL DEFAULT 'offline'
        CHECK (status IN ('online', 'offline')),

    avatar TEXT,
    name VARCHAR(100) NOT NULL,
    nickname VARCHAR(50) NOT NULL UNIQUE,

    -- Register
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
