package main

import (
	"net/http"
)

func (app *app) logoutHandler(w http.ResponseWriter, r *http.Request) {
	// Delete the session row if the request carries a token.
	if cookie, err := r.Cookie("session"); err == nil {
		_, _ = app.db.Exec(r.Context(), "DELETE FROM sessions WHERE token = $1", cookie.Value)
	}

	// Tell the browser to delete the cookie.
	http.SetCookie(w, &http.Cookie{
		Name:     "session",
		Value:    "",
		Path:     "/",
		HttpOnly: true,
		Secure:   true,
		SameSite: http.SameSiteLaxMode,
		MaxAge:   -1,
	})

	w.WriteHeader(http.StatusNoContent)
}