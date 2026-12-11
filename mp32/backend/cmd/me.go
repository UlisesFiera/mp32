package main

import (
	"errors"
	"net/http"

	"github.com/jackc/pgx/v5"
)

func (app *app) meHandler(w http.ResponseWriter, r *http.Request) {
	// Read the session cookie; no cookie means no authenticated user.
	cookie, err := r.Cookie("session")
	if err != nil {
		writeError(w, http.StatusUnauthorized, "not_authenticated", "no active session")
		return
	}

	// Look up the user by token; an expired session counts as invalid.
	var u userResponse
	err = app.db.QueryRow(r.Context(),
		`SELECT u.id, u.name, u.username, u.email, u.created_at
		 FROM sessions s
		 JOIN users u ON u.id = s.user_id
		 WHERE s.token = $1 AND s.expires_at > NOW()`,
		cookie.Value,
	).Scan(&u.ID, &u.Name, &u.Username, &u.Email, &u.CreatedAt)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusUnauthorized, "not_authenticated", "session expired or invalid")
			return
		}
		writeError(w, http.StatusInternalServerError, "internal_error", "could not process request")
		return
	}

	writeJSON(w, http.StatusOK, u)
}