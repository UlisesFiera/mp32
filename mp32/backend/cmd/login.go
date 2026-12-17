package main

import (
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"errors"
	"net/http"
	"strings"

	"github.com/jackc/pgx/v5"
	"golang.org/x/crypto/bcrypt"
)

type loginRequest struct {
	Username string `json:"username"`
	Password string `json:"password"`
}

func (app *app) loginHandler(w http.ResponseWriter, r *http.Request) {
	// 1. Decode the JSON body into loginRequest.
	var req loginRequest
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeError(w, http.StatusBadRequest, "invalid_json", "request body must be a valid JSON object")
		return
	}

	// 2. Normalize the username.
	req.Username = strings.TrimSpace(req.Username)

	// 3. Validate the fields; respond 400 if invalid.
	if len(req.Username) == 0 {
		writeError(w, http.StatusBadRequest, "validation_error", "username is required")
		return
	}
	if len(req.Password) == 0 {
		writeError(w, http.StatusBadRequest, "validation_error", "password is required")
		return
	}

	// 4. Look up the user and the stored hash.
	ctx := r.Context()
	var (
		u            userResponse
		passwordHash string
	)
	err := app.db.QueryRow(ctx,
		"SELECT id, name, username, email, role, created_at, password_hash FROM users WHERE username = $1",
		req.Username,
	).Scan(&u.ID, &u.Name, &u.Username, &u.Email, &u.Role, &u.CreatedAt, &passwordHash)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusUnauthorized, "invalid_credentials", "invalid username or password")
			return
		}
		writeError(w, http.StatusInternalServerError, "internal_error", "could not process request")
		return
	}

	if err := bcrypt.CompareHashAndPassword([]byte(passwordHash), []byte(req.Password)); err != nil {
		writeError(w, http.StatusUnauthorized, "invalid_credentials", "invalid username or password")
		return
	}

	// Generate a random session token.
	tokenBytes := make([]byte, 32)
	if _, err := rand.Read(tokenBytes); err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create session")
		return
	}
	token := hex.EncodeToString(tokenBytes)

	// Store the session with a 7-day expiry.
	_, err = app.db.Exec(ctx,
		"INSERT INTO sessions (token, user_id, expires_at) VALUES ($1, $2, NOW() + INTERVAL '7 days')",
		token, u.ID,
	)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create session")
		return
	}

	// Send the token to the browser in an httpOnly cookie.
	http.SetCookie(w, &http.Cookie{
		Name:     "session",
		Value:    token,
		Path:     "/",
		HttpOnly: true,
		Secure:   true,
		SameSite: http.SameSiteLaxMode,
		MaxAge:   7 * 24 * 60 * 60,
	})

	writeJSON(w, http.StatusOK, u)
}