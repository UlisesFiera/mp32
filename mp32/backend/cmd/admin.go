package main

import (
	"encoding/json"
	"errors"
	"log"
	"net/http"
	"strconv"
	"strings"

	"github.com/go-chi/chi/v5"
	"github.com/jackc/pgx/v5"
	"golang.org/x/crypto/bcrypt"
)

// adminCreateUserRequest is the JSON body of POST /admin/users.
type adminCreateUserRequest struct {
	Name     string `json:"name"`
	Username string `json:"username"`
	Email    string `json:"email"`
	Password string `json:"password"`
	Role     string `json:"role"`
}

func (app *app) adminListUsersHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.rootUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	role := r.URL.Query().Get("role")
	switch role {
	case roleUser, roleEnterprise, roleRoot:
	default:
		writeError(w, http.StatusBadRequest, "validation_error", "role must be user, enterprise or root")
		return
	}

	name := strings.TrimSpace(r.URL.Query().Get("q"))
	rows, err := app.db.Query(r.Context(),
		`SELECT id, name, username, email, role, created_at
		 FROM users
		 WHERE role = $1 AND name ILIKE '%' || $2 || '%'
		 ORDER BY name, username`,
		role, name,
	)
	if err != nil {
		log.Printf("admin list users query failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not list users")
		return
	}
	defer rows.Close()

	users := []userResponse{}
	for rows.Next() {
		var user userResponse
		if err := rows.Scan(
			&user.ID,
			&user.Name,
			&user.Username,
			&user.Email,
			&user.Role,
			&user.CreatedAt,
		); err != nil {
			log.Printf("admin list users scan failed: %v", err)
			writeError(w, http.StatusInternalServerError, "internal_error", "could not list users")
			return
		}
		users = append(users, user)
	}
	if err := rows.Err(); err != nil {
		log.Printf("admin list users rows failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not list users")
		return
	}

	writeJSON(w, http.StatusOK, map[string]any{"users": users})
}

func (app *app) adminDeleteUserHandler(w http.ResponseWriter, r *http.Request) {
	currentUser, err := app.rootUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	userID, err := strconv.ParseInt(chi.URLParam(r, "id"), 10, 64)
	if err != nil || userID < 1 {
		writeError(w, http.StatusBadRequest, "validation_error", "user id must be a positive integer")
		return
	}
	if userID == currentUser.ID {
		writeError(w, http.StatusForbidden, "forbidden", "you cannot delete your own account")
		return
	}

	result, err := app.db.Exec(r.Context(), `DELETE FROM users WHERE id = $1`, userID)
	if err != nil {
		log.Printf("admin delete user failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete user")
		return
	}
	if result.RowsAffected() == 0 {
		writeError(w, http.StatusNotFound, "user_not_found", "no user with that id")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}

func (app *app) adminCreateUserHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.rootUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	var req adminCreateUserRequest
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeError(w, http.StatusBadRequest, "invalid_json", "request body must be a valid JSON object")
		return
	}

	switch req.Role {
	case roleUser, roleEnterprise, roleRoot:
	default:
		writeError(w, http.StatusBadRequest, "validation_error", "role must be user, enterprise or root")
		return
	}

	newUser := createUserRequest{
		Name:     req.Name,
		Username: req.Username,
		Email:    req.Email,
		Password: req.Password,
	}
	if msg := validateNewUser(&newUser); msg != "" {
		writeError(w, http.StatusBadRequest, "validation_error", msg)
		return
	}

	hash, err := bcrypt.GenerateFromPassword([]byte(newUser.Password), bcrypt.DefaultCost)
	if err != nil {
		log.Printf("admin create user hash failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not process request")
		return
	}

	user, err := app.createUser(r.Context(), createUserParams{
		name:         newUser.Name,
		username:     newUser.Username,
		email:        newUser.Email,
		passwordHash: string(hash),
		role:         req.Role,
	})
	if err != nil {
		switch {
		case errors.Is(err, errEmailTaken):
			writeError(w, http.StatusConflict, "email_taken", "email is already registered")
		case errors.Is(err, errUsernameTaken):
			writeError(w, http.StatusConflict, "username_taken", "username is already taken")
		default:
			log.Printf("admin create user failed: %v", err)
			writeError(w, http.StatusInternalServerError, "internal_error", "could not create user")
		}
		return
	}

	writeJSON(w, http.StatusCreated, user)
}

func (app *app) adminRemoveAlbumHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.rootUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	username := strings.TrimSpace(chi.URLParam(r, "username"))
	serial := strings.TrimSpace(chi.URLParam(r, "serial"))
	ctx := r.Context()

	var userID int64
	if err := app.db.QueryRow(ctx, `SELECT id FROM users WHERE username = $1`, username).Scan(&userID); err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("admin remove album lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove album")
		return
	}

	var albumID int64
	if err := app.db.QueryRow(ctx, `SELECT id FROM albums WHERE serial_number = $1`, serial).Scan(&albumID); err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "album_not_found", "no album with that serial_number")
			return
		}

		log.Printf("admin remove album lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove album")
		return
	}

	if _, err := app.db.Exec(ctx,
		`DELETE FROM user_albums WHERE user_id = $1 AND album_id = $2`,
		userID, albumID,
	); err != nil {
		log.Printf("admin remove album failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove album")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}

func (app *app) adminRemoveFriendHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.rootUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	username := strings.TrimSpace(chi.URLParam(r, "username"))
	friend := strings.TrimSpace(chi.URLParam(r, "friend"))
	ctx := r.Context()

	var userID int64
	if err := app.db.QueryRow(ctx, `SELECT id FROM users WHERE username = $1`, username).Scan(&userID); err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("admin remove friend lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove friendship")
		return
	}

	var friendID int64
	if err := app.db.QueryRow(ctx, `SELECT id FROM users WHERE username = $1`, friend).Scan(&friendID); err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("admin remove friend lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove friendship")
		return
	}

	a, b := userID, friendID
	if a > b {
		a, b = b, a
	}

	tx, err := app.db.Begin(ctx)
	if err != nil {
		log.Printf("admin remove friend begin failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove friendship")
		return
	}
	defer tx.Rollback(ctx)

	if _, err := tx.Exec(ctx,
		`DELETE FROM friendships WHERE user_a = $1 AND user_b = $2`,
		a, b,
	); err != nil {
		log.Printf("admin remove friend delete failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove friendship")
		return
	}

	if _, err := tx.Exec(ctx,
		`UPDATE notifications SET resolved_at = NOW()
		 WHERE type = 'friend_request' AND resolved_at IS NULL
		   AND ((user_id = $1 AND actor_id = $2) OR (user_id = $2 AND actor_id = $1))`,
		userID, friendID,
	); err != nil {
		log.Printf("admin remove friend resolve failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove friendship")
		return
	}

	if err := tx.Commit(ctx); err != nil {
		log.Printf("admin remove friend commit failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not remove friendship")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}
