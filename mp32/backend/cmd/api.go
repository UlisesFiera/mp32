package main

import (
	"context"
	"log"
	"net/http"
	"time"

	"github.com/go-chi/chi/v5"
	"github.com/go-chi/chi/v5/middleware"
	"github.com/jackc/pgx/v5/pgxpool"
)

type app struct {
	config config
	db     *pgxpool.Pool
}

type config struct {
	addr string
	db   dbConfig
}

type dbConfig struct {
	dsn string
}

func (app *app) mount() http.Handler {
	router := chi.NewRouter()

	router.Use(middleware.RequestID)
	router.Use(middleware.Logger)
	router.Use(middleware.Recoverer)
	router.Use(middleware.Timeout(60 * time.Second))
	router.Get("/health", app.healthHandler)
	router.Get("/db-health", app.dbHealthHandler)
	router.Post("/users", app.createUserHandler)
	router.Get("/users", app.searchUsersHandler)
	router.Post("/admin/users", app.adminCreateUserHandler)
	router.Get("/admin/users", app.adminListUsersHandler)
	router.Delete("/admin/users/{id}", app.adminDeleteUserHandler)
	router.Delete("/admin/users/{username}/albums/{serial}", app.adminRemoveAlbumHandler)
	router.Delete("/admin/users/{username}/friends/{friend}", app.adminRemoveFriendHandler)
	router.Post("/albums", app.createAlbumHandler)
	router.Delete("/albums/{serial}", app.deleteAlbumHandler)
	router.Post("/albums/{serial}/songs", app.addSongHandler)
	router.Delete("/albums/{serial}/songs/{track_n}", app.deleteSongHandler)
	router.Post("/login", app.loginHandler)
	router.Get("/auth", app.authHandler)
	router.Post("/logout", app.logoutHandler)
	router.Get("/collection", app.collectionHandler)
	router.Get("/friends", app.listFriendsHandler)
	router.Post("/friends", app.requestFriendHandler)
	router.Post("/friends/{username}/accept", app.acceptFriendHandler)
	router.Delete("/friends/{username}", app.deleteFriendHandler)
	router.Get("/notifications", app.listNotificationsHandler)
	router.Post("/notifications/{id}/read", app.readNotificationHandler)
	router.Get("/messages/{username}", app.conversationHandler)
	router.Post("/messages/{username}", app.sendMessageHandler)
	router.Post("/messages/{username}/read", app.readConversationHandler)
	return router
}

func (app *app) healthHandler(
	w http.ResponseWriter,
	r *http.Request,
) {
	w.WriteHeader(http.StatusOK)
	w.Write([]byte("Server up!\n"))
}

func (app *app) dbHealthHandler(
	w http.ResponseWriter,
	r *http.Request,
) {
	ctx, cancel := context.WithTimeout(
		r.Context(),
		3*time.Second,
	)
	defer cancel()

	if err := app.db.Ping(ctx); err != nil {
		log.Printf("Database health check failed: %v", err)

		http.Error(
			w,
			"Database unavailable",
			http.StatusServiceUnavailable,
		)
		return
	}

	w.WriteHeader(http.StatusOK)
	w.Write([]byte("PostgreSQL connection established!\n"))
}

func (app *app) run(handler http.Handler) error {
	server := &http.Server{
		Addr:         app.config.addr,
		Handler:      handler,
		WriteTimeout: time.Second * 30,
		ReadTimeout:  time.Second * 10,
		IdleTimeout:  time.Minute,
	}

	log.Printf("Server is up! Addr %s", app.config.addr)
	return server.ListenAndServe()
}
