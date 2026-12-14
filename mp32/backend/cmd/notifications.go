package main

import (
	"encoding/json"
	"log"
	"net/http"
	"strconv"
	"time"

	"github.com/go-chi/chi/v5"
)

// notificationEntry is one inbox row, already shaped for the frontend.
type notificationEntry struct {
	ID        int64           `json:"id"`
	Type      string          `json:"type"`
	Actor     *friendEntry    `json:"actor"`
	Payload   json.RawMessage `json:"payload"`
	CreatedAt time.Time       `json:"created_at"`
	Read      bool            `json:"read"`
	Resolved  bool            `json:"resolved"`
}

func (app *app) listNotificationsHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	// The cursor is the highest id the client already has.
	after, _ := strconv.ParseInt(r.URL.Query().Get("after"), 10, 64)

	rows, err := app.db.Query(r.Context(),
		`SELECT n.id, n.type, n.payload::text, n.created_at,
		        n.read_at IS NOT NULL, n.resolved_at IS NOT NULL,
		        u.username, u.name
		 FROM notifications n
		 LEFT JOIN users u ON u.id = n.actor_id
		 WHERE n.user_id = $1 AND n.id > $2
		 ORDER BY n.id DESC
		 LIMIT 50`,
		me.ID, after,
	)
	if err != nil {
		log.Printf("list notifications failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load notifications")
		return
	}
	defer rows.Close()

	items := []notificationEntry{}
	for rows.Next() {
		var n notificationEntry
		var payload string
		var username *string
		var name *string

		if err := rows.Scan(&n.ID, &n.Type, &payload, &n.CreatedAt, &n.Read, &n.Resolved, &username, &name); err != nil {
			log.Printf("list notifications scan failed: %v", err)
			writeError(w, http.StatusInternalServerError, "internal_error", "could not load notifications")
			return
		}

		n.Payload = json.RawMessage(payload)
		if username != nil && name != nil {
			n.Actor = &friendEntry{Username: *username, Name: *name}
		}

		items = append(items, n)
	}
	if err := rows.Err(); err != nil {
		log.Printf("list notifications failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load notifications")
		return
	}

	// The badge needs the real count, not the count of the first page.
	var unread int64
	if err := app.db.QueryRow(r.Context(),
		`SELECT count(*) FROM notifications WHERE user_id = $1 AND read_at IS NULL`,
		me.ID,
	).Scan(&unread); err != nil {
		log.Printf("count unread failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load notifications")
		return
	}

	writeJSON(w, http.StatusOK, map[string]any{
		"unread":        unread,
		"notifications": items,
	})
}

func (app *app) readNotificationHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	id, err := strconv.ParseInt(chi.URLParam(r, "id"), 10, 64)
	if err != nil {
		writeError(w, http.StatusBadRequest, "validation_error", "id must be a number")
		return
	}

	tag, err := app.db.Exec(r.Context(),
		`UPDATE notifications SET read_at = COALESCE(read_at, NOW())
		 WHERE id = $1 AND user_id = $2`,
		id, me.ID,
	)
	if err != nil {
		log.Printf("read notification failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not mark notification")
		return
	}

	if tag.RowsAffected() == 0 {
		writeError(w, http.StatusNotFound, "notification_not_found", "no notification with that id")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}