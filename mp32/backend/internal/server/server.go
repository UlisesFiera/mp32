
package server

import (
	"log"
	"net/http"
	"time"

	"github.com/jackc/pgx/v5/pgxpool"
)

type Config struct {
	Addr string
}

type App struct {
	config Config
	db     *pgxpool.Pool
}

func NewApp(config Config, db *pgxpool.Pool) *App {
	return &App{
		config: config,
		db:     db,
	}
}

func (app *App) Run() error {
	handler := app.Mount()

	server := &http.Server{
		Addr:         app.config.Addr,
		Handler:      handler,
		WriteTimeout: 30 * time.Second,
		ReadTimeout:  10 * time.Second,
		IdleTimeout:  time.Minute,
	}

	log.Printf("Server is up! Addr %s", app.config.Addr)

	return server.ListenAndServe()
}
