package main

import (
	"context"
	"encoding/json"
	"errors"
	"net/http"
	"net/mail"
	"strings"
	"time"

	"github.com/jackc/pgx/v5/pgconn"
	"golang.org/x/crypto/bcrypt"
)

type createUserRequest struct {
	Name		string	`json:"name"`
	Username	string	`json:"username"`
	Email		string	`json:"email"`
	Password	string	`json:"password"`
}

type userResponse struct {
	ID        int64     `json:"id"`
	Name      string    `json:"name"`
	Username  string    `json:"username"`
	Email     string    `json:"email"`
	Role      string    `json:"role"`
	CreatedAt time.Time `json:"created_at"`
}

type createUserParams struct {
	name         string
	username     string
	email        string
	passwordHash string
	role         string
}

func validateNewUser(req *createUserRequest) string {
	// Normalize the input before validating it.
	req.Name = strings.TrimSpace(req.Name)
	req.Username = strings.TrimSpace(req.Username)
	req.Email = strings.ToLower(strings.TrimSpace(req.Email))

	if len(req.Name) == 0 || len(req.Name) > 100 {
		return "name is required and must be at most 100 characters"
	}
	if len(req.Username) == 0 || len(req.Username) > 50 {
		return "username is required and must be at most 50 characters"
	}
	for _, r := range req.Username {
		valid := (r >= 'a' && r <= 'z') || (r >= 'A' && r <= 'Z') ||
			(r >= '0' && r <= '9') || r == '_' || r == '.' || r == '-'
		if !valid {
			return "username may only contain letters, numbers, underscore, dot or hyphen"
		}
	}
	if len(req.Email) == 0 {
		return "email is required"
	}
	if _, err := mail.ParseAddress(req.Email); err != nil {
		return "email must be a valid address"
	}
	if len(req.Password) < 8 {
		return "password must be at least 8 characters"
	}
	return ""
}

func (app *app) createUserHandler(w http.ResponseWriter, r *http.Request) {
	// Decode the JSON body into a createUserRequest.
	var req createUserRequest
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeError(w, http.StatusBadRequest, "invalid_json", "request body must be a valid JSON object")
		return
	}

	// Validate the fields; validateCreateUser returns an empty string when valid.
	if msg := validateNewUser(&req); msg != "" {
		writeError(w, http.StatusBadRequest, "validation_error", msg)
		return
	}

	// Hash the password; the plaintext never reaches the database.
	hash, err := bcrypt.GenerateFromPassword([]byte(req.Password), bcrypt.DefaultCost)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not process request")
		return
	}

	// Insert the user and get back the stored row.
	user, err := app.createUser(r.Context(), createUserParams{
		name:         req.Name,
		username:     req.Username,
		email:        req.Email,
		passwordHash: string(hash),
		role:         roleUser,
	})

	if err != nil {
		switch {
		case errors.Is(err, errEmailTaken):
			writeError(w, http.StatusConflict, "email_taken", "email is already registered")
		case errors.Is(err, errUsernameTaken):
			writeError(w, http.StatusConflict, "username_taken", "username is already taken")
		default:
			writeError(w, http.StatusInternalServerError, "internal_error", "could not create user")
		}
		return
	}

	writeJSON(w, http.StatusCreated, user)
}

var (
	errEmailTaken    = errors.New("email already registered")
	errUsernameTaken = errors.New("username already taken")
)

func (app *app) createUser(ctx context.Context, p createUserParams) (userResponse, error) {
	const query = `
		INSERT INTO users (name, username, email, password_hash, role)
		VALUES ($1, $2, $3, $4, $5)
		RETURNING id, name, username, email, role, created_at`

	var u userResponse
	err := app.db.QueryRow(ctx, query, p.name, p.username, p.email, p.passwordHash, p.role).
		Scan(&u.ID, &u.Name, &u.Username, &u.Email, &u.Role, &u.CreatedAt)
	if err != nil {
		var pgErr *pgconn.PgError
		if errors.As(err, &pgErr) && pgErr.Code == "23505" {
			switch pgErr.ConstraintName {
			case "users_email_key":
				return userResponse{}, errEmailTaken
			case "users_username_key":
				return userResponse{}, errUsernameTaken
			}
		}
		return userResponse{}, err
	}
	return u, nil
}

// userPublic is what one user may see about another user.
type userPublic struct {
	Username   string `json:"username"`
	Name       string `json:"name"`
	Friendship string `json:"friendship"`
}

func (app *app) searchUsersHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.appUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	// An empty query lists everyone, which is what an empty explore page shows.
	q := "%" + strings.TrimSpace(r.URL.Query().Get("q")) + "%"

	rows, err := app.db.Query(r.Context(),
		`SELECT u.username, u.name,
		        CASE
		            WHEN f.status IS NULL THEN 'none'
		            WHEN f.status = 'pending' AND f.requested_by = $1 THEN 'pending_out'
		            WHEN f.status = 'pending' THEN 'pending_in'
		            ELSE f.status
		        END AS friendship
		 FROM users u
		 LEFT JOIN friendships f
		        ON f.user_a = LEAST(u.id, $1)
		       AND f.user_b = GREATEST(u.id, $1)
		 WHERE u.id <> $1
		   AND (u.username ILIKE $2 OR u.name ILIKE $2)
		 ORDER BY u.username
		 LIMIT 20`,
		me.ID, q,
	)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not search users")
		return
	}
	defer rows.Close()

	users := []userPublic{}
	for rows.Next() {
		var u userPublic
		if err := rows.Scan(&u.Username, &u.Name, &u.Friendship); err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error", "could not search users")
			return
		}

		users = append(users, u)
	}
	if err := rows.Err(); err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not search users")
		return
	}

	writeJSON(w, http.StatusOK, map[string]any{"users": users})
}
